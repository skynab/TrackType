#include "whisperdecoder.h"

#include "ggml-backend.h"
#include "gpuchoice.h"
#include "logging.h"
#include "nonspeechfilter.h"
#include "whisper.h"

#include <QByteArray>
#include <QThread>
#include <mutex>

#if defined(TRACKTYPE_VULKAN) && defined(Q_OS_WIN)
#include <QLibrary>
#endif

namespace {
// whisper.cpp and ggml's messages, into tracktype.whisper instead of stderr.
// They come a piece at a time (GGML_LOG_LEVEL_CONT continues the last one) and
// end with a newline, so each thread gathers a line before logging it.
void logFromWhisper(ggml_log_level level, const char* text, void*)
{
    thread_local QByteArray line;
    thread_local ggml_log_level lineLevel = GGML_LOG_LEVEL_INFO;
    if (level != GGML_LOG_LEVEL_CONT) {
        line.clear();
        lineLevel = level;
    }
    line += text;
    if (!line.endsWith('\n'))
        return;
    line.chop(1);

    switch (lineLevel) {
    case GGML_LOG_LEVEL_ERROR: qCCritical(lcWhisper, "%s", line.constData()); break;
    case GGML_LOG_LEVEL_WARN:  qCWarning(lcWhisper,  "%s", line.constData()); break;
    case GGML_LOG_LEVEL_DEBUG: qCDebug(lcWhisper,    "%s", line.constData()); break;
    default:                   qCInfo(lcWhisper,     "%s", line.constData()); break;
    }
    line.clear();
}

// Before ggml first looks for GPUs: without vulkan-1.dll, which comes with the
// graphics driver, looking would end the app (it is loaded on first use).
void skipMissingVulkan()
{
#if defined(TRACKTYPE_VULKAN) && defined(Q_OS_WIN)
    QLibrary loader(QStringLiteral("vulkan-1"));
    if (!loader.load()) {
        qCInfo(lcStt, "no Vulkan here: using the CPU");
        qputenv("GGML_DISABLE_VULKAN", "1");
    }
#endif
}

// Before anything else is asked of whisper or ggml.
void prepareWhisper()
{
    static std::once_flag done;
    std::call_once(done, []{
        whisper_log_set(&logFromWhisper, nullptr);
        ggml_log_set(&logFromWhisper, nullptr);   // looking for GPUs logs too
        skipMissingVulkan();
    });
}

#if defined(TRACKTYPE_METAL) || defined(TRACKTYPE_VULKAN)
// The GPUs, in the order whisper_context_params::gpu_device counts them.
QList<GpuChoice::Gpu> gpus()
{
    QList<GpuChoice::Gpu> found;
    for (size_t i = 0; i < ggml_backend_dev_count(); ++i) {
        ggml_backend_dev_t dev = ggml_backend_dev_get(i);
        const auto type = ggml_backend_dev_type(dev);
        if (type != GGML_BACKEND_DEVICE_TYPE_GPU && type != GGML_BACKEND_DEVICE_TYPE_IGPU)
            continue;
        size_t free = 0, total = 0;
        ggml_backend_dev_memory(dev, &free, &total);
        found.append({type == GGML_BACKEND_DEVICE_TYPE_IGPU, quint64(total)});
    }
    return found;
}
#endif

// CPU threads for one whisper call: all cores, up to 8 (more stops helping).
int decodeThreads()
{
    return qBound(1, QThread::idealThreadCount(), 8);
}
} // namespace

std::unique_ptr<WhisperDecoder> WhisperDecoder::load(const QString& path)
{
    prepareWhisper();

    const QByteArray file = path.toUtf8();
    whisper_context_params cparams = whisper_context_default_params();
    whisper_context* ctx = nullptr;
#if defined(TRACKTYPE_METAL) || defined(TRACKTYPE_VULKAN)
    // Without a GPU it can use, whisper takes the CPU by itself; one that fails
    // to load the model leaves it to the CPU below.
    cparams.use_gpu = true;
    cparams.gpu_device = qMax(0, GpuChoice::preferred(gpus()));
    ctx = whisper_init_from_file_with_params(file.constData(), cparams);
    if (!ctx)
        qCWarning(lcStt, "could not load the model on the GPU: trying the CPU");
#endif
    if (!ctx) {
        cparams.use_gpu = false;
        ctx = whisper_init_from_file_with_params(file.constData(), cparams);
    }
    if (!ctx)
        return nullptr;
    return std::unique_ptr<WhisperDecoder>(new WhisperDecoder(ctx));
}

bool WhisperDecoder::hasFastGpu()
{
#if defined(TRACKTYPE_METAL)
    return true;    // every Apple silicon GPU is
#elif defined(TRACKTYPE_VULKAN)
    prepareWhisper();
    return GpuChoice::runsLargeModel(gpus());
#else
    return false;
#endif
}

WhisperDecoder::~WhisperDecoder()
{
    whisper_free(m_ctx);
}

bool WhisperDecoder::isMultilingual() const
{
    return whisper_is_multilingual(m_ctx);
}

SpeechDecoder::Detection WhisperDecoder::detectLanguage(const std::vector<float>& samples)
{
    const int threads = decodeThreads();
    if (whisper_pcm_to_mel(m_ctx, samples.data(), int(samples.size()), threads) != 0)
        return {};
    std::vector<float> probs(size_t(whisper_lang_max_id()) + 1, 0.0f);
    const int id = whisper_lang_auto_detect(m_ctx, 0, threads, probs.data());
    if (id < 0)
        return {};
    return { QString::fromLatin1(whisper_lang_str(id)), probs[size_t(id)] };
}

std::optional<QString> WhisperDecoder::transcribe(const std::vector<float>& samples,
                                                  const Request& request)
{
    const bool beam = request.beamSize > 1;
    whisper_full_params p = whisper_full_default_params(
        beam ? WHISPER_SAMPLING_BEAM_SEARCH : WHISPER_SAMPLING_GREEDY);
    if (beam)
        p.beam_search.beam_size = request.beamSize;
    p.n_threads        = decodeThreads();
    p.print_progress   = false;
    p.print_realtime   = false;
    p.print_special    = false;
    p.print_timestamps = false;
    p.no_timestamps    = true;
    p.single_segment   = request.preview;
    p.no_context       = true;     // context comes only from the prompt below
    p.translate        = false;
    p.suppress_blank   = true;

    // Kept alive for the duration of the call: whisper holds the pointers.
    const QByteArray lang   = request.language.toUtf8();
    const QByteArray prompt = request.prompt.toUtf8();
    p.language = lang.constData();
    if (!prompt.isEmpty())
        p.initial_prompt = prompt.constData();

    if (whisper_full(m_ctx, p, samples.data(), int(samples.size())) != 0)
        return std::nullopt;

    QString text;
    const int segs = whisper_full_n_segments(m_ctx);
    for (int i = 0; i < segs; ++i)
        text += QString::fromUtf8(whisper_full_get_segment_text(m_ctx, i));
    return NonSpeechFilter::clean(text);
}
