#pragma once

#include <QList>
#include <QtGlobal>

// Which of the computer's GPUs to decode on, and what it can be asked to do.
// Pure logic, apart from WhisperDecoder, which asks the drivers, so that it is
// tested without a GPU.
namespace GpuChoice {

struct Gpu
{
    bool    integrated  = false;   // shares the CPU's memory
    quint64 memoryBytes = 0;
};

// The index in `gpus` of the one to use: the first with memory of its own, else
// the first there is; -1 when there is none.  (whisper.cpp would take the first,
// which on a laptop with two can be the slow one.)
inline int preferred(const QList<Gpu>& gpus)
{
    for (int i = 0; i < gpus.size(); ++i) {
        if (!gpus[i].integrated)
            return i;
    }
    return gpus.isEmpty() ? -1 : 0;
}

// The Large model takes some 1.5 GB as it decodes; the rest is for the desktop
// and other apps.  A "4 GB" card reports a little less than that.
constexpr quint64 kLargeModelMemory = quint64(3) * 1024 * 1024 * 1024;

// Whether the preferred GPU is fit for the Large model.  An integrated one is
// taken not to be: many are no faster than the CPU, which is too slow for it.
inline bool runsLargeModel(const QList<Gpu>& gpus)
{
    const int i = preferred(gpus);
    return i >= 0 && !gpus[i].integrated && gpus[i].memoryBytes >= kLargeModelMemory;
}

} // namespace GpuChoice
