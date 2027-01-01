#include <filesystem>

#include "base/progress.h"
#include "base/files.h"
#include "base/hsv.h"
#include "base/text.h"
#include "base/time.h"
#include "base/sha256.h"
#include "base/memory.h"
#include "check.h"
#include "fakes.h"

using namespace kortavo;

TEST(times_are_written_like_clocks) {
    CHECK_EQ(std::string("0:05"), clockText(5 * kSecond));
    CHECK_EQ(std::string("1:02:03"), clockText(3723 * kSecond));
    CHECK_EQ(std::string("1:05.3"), preciseClockText(65 * kSecond + 390'000));
    CHECK_EQ(std::string("0:00.0"), preciseClockText(-5));
}

TEST(text_is_cut_at_characters) {
    const std::string text = "aç€😀";
    CHECK_EQ(size_t{4}, characterCount(text));
    CHECK_EQ(size_t{1}, characterStart(text, 2));
    CHECK_EQ(size_t{6}, nextCharacter(text, 3));
    CHECK_EQ(std::string("ok é"), validUtf8("ok\xff \xc3\xa9\xc3"));
}

TEST(letters_of_every_keyboard_become_capitals) {
    CHECK_EQ(std::string("ABC ÇÃO 1½ ß"), capitals("abc ção 1½ ß"));
    CHECK_EQ(std::string("ZAŻÓŁĆ GĘŚLĄ JAŹŃ"), capitals("zażółć gęślą jaźń"));  // Polish
    CHECK_EQ(std::string("PŘÍLIŠ ŽLUŤOUČKÝ KŮŇ"), capitals("příliš žluťoučký kůň"));  // Czech
    CHECK_EQ(std::string("ȘTIINȚĂ, ŐRÜLT ŰR"), capitals("știință, őrült űr"));  // Romanian, Hungarian
    CHECK_EQ(std::string("IŞIK"), capitals("ışık"));  // Turkish
    CHECK_EQ(std::string("TIẾNG VIỆT"), capitals("tiếng việt"));
    CHECK_EQ(std::string("ΚΑΛΗΜΈΡΑ ΌΛΟΥΣ"), capitals("καλημέρα όλους"));
    CHECK_EQ(std::string("ПРИВЕТ ЁЖ ҐАНОК ҚАЗАҚ"), capitals("привет ёж ґанок қазақ"));
    CHECK_EQ(std::string("日本 😀 ÷"), capitals("日本 😀 ÷"));
    CHECK_EQ(std::string("ÇÃO ŁŃ Ÿ"), capitals("ÇÃO ŁŃ ÿ"));
}

TEST(lines_end_in_three_ways) {
    CHECK_EQ(size_t{4}, linesOf("a\nb\r\nc\rd").size());
    CHECK_EQ(size_t{3}, linesOf("a\n\nb").size());
}

TEST(progress_tells_what_it_is_at_and_counts_within_its_part) {
    Progress progress;
    progress.beginPart(0.5, 1, "Copying");
    progress.count(30, 60, Progress::Unit::Bytes);
    CHECK_EQ(0.75f, progress.fraction());
    const Progress::Stage first = progress.stage();
    CHECK_EQ(std::string("Copying"), first.name);
    CHECK_EQ(int64_t{30}, first.done);
    progress.count(90, 0, Progress::Unit::Bytes);  // a total nobody knows leaves the bar where it is
    CHECK_EQ(0.75f, progress.fraction());
    progress.enter("Checking");
    CHECK(progress.stage().number != first.number && progress.stage().total == 0);
}

TEST(a_file_is_known_by_its_sum) {
    const fakes::TemporaryFolder folder;
    const std::string path = files::join(folder.path(), "file");
    CHECK(sha256Of(path).empty());
    CHECK(files::write(path, "abc").ok());
    CHECK_EQ(std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), sha256Of(path));
    CHECK(files::write(path, std::string(1'000'000, 'a')).ok());
    CHECK_EQ(std::string("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"), sha256Of(path));
    CHECK(files::write(path, std::string(size_t{1} << 18, 'a')).ok());  // no more than one full piece
    CHECK_EQ(size_t{64}, sha256Of(path).size());
}

TEST(a_file_is_replaced_as_a_whole_or_not_at_all) {
    const fakes::TemporaryFolder folder;
    const std::string path = files::join(folder.path(), "project.json");
    for (const auto write : {files::write, files::writeToDisk}) {
        CHECK(write(path, "the first").ok() && write(path, "2nd").ok());
        CHECK_EQ(std::string("2nd"), files::read(path).value_or(""));
        CHECK_EQ(size_t{1}, files::entriesOf(folder.path()).size());  // nothing half written is left
        CHECK(!write(files::join(folder.path(), "missing/project.json"), "x").ok());
    }
}

TEST(only_the_beginning_of_a_large_file_is_read) {
    const std::string path = (std::filesystem::temp_directory_path() / "kortavo-beginning").string();
    CHECK(files::write(path, "0123456789").ok());
    CHECK_EQ(std::string("0123"), files::readBeginning(path, 4).value_or(""));
    CHECK_EQ(std::string("0123456789"), files::readBeginning(path, 100).value_or(""));
    std::filesystem::remove(path);
    CHECK(!files::readBeginning(path, 4));
}

TEST(little_memory_is_noticed) {
    CHECK(!kortavo::isMemoryTight("MemTotal:        7800000 kB\nMemFree: 90000 kB\nMemAvailable:    2400000 kB\n"));
    CHECK(kortavo::isMemoryTight("MemTotal:        7800000 kB\nMemFree: 90000 kB\nMemAvailable:     800000 kB\n"));
    CHECK(kortavo::isMemoryTight("MemTotal:        3800000 kB\nMemAvailable:     600000 kB\n"));
    CHECK(!kortavo::isMemoryTight("MemTotal:        1900000 kB\nMemAvailable:     600000 kB\n"));  // small phones always have little
    CHECK(!kortavo::isMemoryTight(""));
}

TEST(colors_go_to_hues_and_to_text_and_back) {
    for (const uint32_t rgb : {0x000000u, 0xFFFFFFu, 0x7A818Bu, 0xFF5238u, 0x18A999u, 0x8A56E8u, 0x00FF01u}) {
        const Color color = Color::fromHex(rgb);
        CHECK(Hsv::from(color).color() == color);
        CHECK(colorFromHex(hexOf(color)) == color);
    }
    CHECK_EQ(120.0f, Hsv::from({0, 200, 0}).hue);
    CHECK(Hsv({360, 1, 1}).color() == Color::fromHex(0xFF0000));
    CHECK(colorFromHex(" 1a2b3c ") == Color::fromHex(0x1A2B3C));
    CHECK(colorFromHex("#f80") == Color::fromHex(0xFF8800));
    for (const std::string_view wrong : {"", "#12345", "12345g", "#1234567"}) CHECK(!colorFromHex(wrong));
}
