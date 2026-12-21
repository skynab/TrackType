#include <QtTest>

#include "x11typing.h"

// X11Typing: from a core keyboard map to which keys are pressed and which
// spare keycodes are remapped, and in how many rounds.  No X server: the map
// is made up here, the way XGetKeyboardMapping returns one.

using namespace X11Typing;

namespace {

// Keysyms for Latin-1 characters are their code points (X11's keysymdef.h).
constexpr KeySym ks(char c) { return KeySym(static_cast<unsigned char>(c)); }

QList<KeySym> keysyms(const char* text)
{
    QList<KeySym> out;
    for (const char* c = text; *c; ++c)
        out << ks(*c);
    return out;
}

// A small map from keycode 8, four keysyms per keycode (group 1 plain and
// Shift, group 2 plain and Shift):
//   8  a A          11 (empty)
//   9  b B          12 1 !  ж Ж   (a second group on this one)
//   10 (empty)      13 space
//   14 ! (plain)    — "!" is on 12 with Shift too: the plain one wins
constexpr int kMin = 8;
constexpr int kMax = 14;
constexpr int kPer = 4;
const KeySym kMap[] = {
    ks('a'), ks('A'), 0, 0,
    ks('b'), ks('B'), 0, 0,
    0, 0, 0, 0,
    0, 0, 0, 0,
    ks('1'), ks('!'), 0x6d6, 0x6f6,
    ks(' '), 0, 0, 0,
    ks('!'), 0, 0, 0,
};

Keyboard sampleKeyboard(bool canShift = true)
{
    return Keyboard::fromCoreMap(kMap, kMin, kMax, kPer, canShift);
}

} // namespace

class X11TypingTest : public QObject
{
    Q_OBJECT

private slots:
    void keyboardFromCoreMap();
    void withoutShiftOnlyThePlainLevelCounts();
    void textOnTheKeyboardNeedsNoRemap();
    void otherCharactersGoThroughSpares();
    void aRepeatedCharacterReusesItsSpare();
    void moreCharactersThanSparesTakeMoreRounds();
    void withoutSparesTheRestIsDropped();
    void emptyMapGivesAnEmptyKeyboard();
};

void X11TypingTest::keyboardFromCoreMap()
{
    const Keyboard kb = sampleKeyboard();
    QCOMPARE(kb.spares, (QList<int>{10, 11}));
    QCOMPARE(kb.keys.value(ks('a')), (Key{8, false}));
    QCOMPARE(kb.keys.value(ks('A')), (Key{8, true}));
    QCOMPARE(kb.keys.value(ks('B')), (Key{9, true}));
    QCOMPARE(kb.keys.value(ks(' ')), (Key{13, false}));
    QCOMPARE(kb.keys.value(ks('!')), (Key{14, false}));   // plain beats Shift
    QVERIFY(!kb.keys.contains(0x6d6));                    // the second group is not used
    QVERIFY(!kb.keys.contains(kNoSymbol));
}

void X11TypingTest::withoutShiftOnlyThePlainLevelCounts()
{
    const Keyboard kb = sampleKeyboard(/*canShift*/ false);
    QVERIFY(kb.keys.contains(ks('a')));
    QVERIFY(!kb.keys.contains(ks('A')));
}

void X11TypingTest::textOnTheKeyboardNeedsNoRemap()
{
    const Plan p = plan(keysyms("Ab a!"), sampleKeyboard());
    QCOMPARE(p.steps.size(), 1);
    QVERIFY(p.steps[0].remaps.isEmpty());
    QCOMPARE(p.steps[0].presses, (QList<Key>{
        {8, true}, {9, false}, {13, false}, {8, false}, {14, false}}));
    QVERIFY(p.usedSpares.isEmpty());
    QCOMPARE(p.dropped, 0);
}

void X11TypingTest::otherCharactersGoThroughSpares()
{
    const KeySym euro = 0x20ac;
    const Plan p = plan({ks('a'), euro, ks('b')}, sampleKeyboard());
    QCOMPARE(p.steps.size(), 1);
    QCOMPARE(p.steps[0].remaps, (QList<std::pair<int, KeySym>>{{10, euro}}));
    QCOMPARE(p.steps[0].presses, (QList<Key>{{8, false}, {10, false}, {9, false}}));
    QCOMPARE(p.usedSpares, QList<int>{10});
}

void X11TypingTest::aRepeatedCharacterReusesItsSpare()
{
    const Plan p = plan(keysyms("zaz"), sampleKeyboard());
    QCOMPARE(p.steps.size(), 1);
    QCOMPARE(p.steps[0].remaps.size(), 1);
    QCOMPARE(p.steps[0].presses, (QList<Key>{{10, false}, {8, false}, {10, false}}));
}

// Two spares, five characters not on the keyboard: remapped two at a time, in
// three rounds, the presses in the text's order.
void X11TypingTest::moreCharactersThanSparesTakeMoreRounds()
{
    const Plan p = plan(keysyms("xyazwv"), sampleKeyboard());
    QCOMPARE(p.steps.size(), 3);
    QCOMPARE(p.steps[0].remaps, (QList<std::pair<int, KeySym>>{{10, ks('x')}, {11, ks('y')}}));
    QCOMPARE(p.steps[0].presses, (QList<Key>{{10, false}, {11, false}, {8, false}}));
    QCOMPARE(p.steps[1].remaps, (QList<std::pair<int, KeySym>>{{10, ks('z')}, {11, ks('w')}}));
    QCOMPARE(p.steps[1].presses, (QList<Key>{{10, false}, {11, false}}));
    QCOMPARE(p.steps[2].remaps, (QList<std::pair<int, KeySym>>{{10, ks('v')}}));
    QCOMPARE(p.steps[2].presses, (QList<Key>{{10, false}}));
    QCOMPARE(p.usedSpares, (QList<int>{10, 11}));
    QCOMPARE(p.dropped, 0);
}

void X11TypingTest::withoutSparesTheRestIsDropped()
{
    Keyboard kb = sampleKeyboard();
    kb.spares.clear();
    const Plan p = plan(keysyms("axb"), kb);
    QCOMPARE(p.dropped, 1);
    QCOMPARE(p.steps.size(), 1);
    QCOMPARE(p.steps[0].presses, (QList<Key>{{8, false}, {9, false}}));
}

void X11TypingTest::emptyMapGivesAnEmptyKeyboard()
{
    const Keyboard kb = Keyboard::fromCoreMap(nullptr, kMin, kMax, kPer, true);
    QVERIFY(kb.keys.isEmpty());
    QVERIFY(kb.spares.isEmpty());
    QVERIFY(plan({}, kb).steps.isEmpty());
}

QTEST_GUILESS_MAIN(X11TypingTest)
#include "tst_x11typing.moc"
