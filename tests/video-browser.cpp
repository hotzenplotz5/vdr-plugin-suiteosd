#include "../video_browser.h"
#include <cassert>
#include <fstream>
#include <iostream>

using namespace suiteosd;

int main(int argc, char **argv)
{
    assert(argc == 2);

    struct MetadataCase {
        const char *filename;
        const char *title;
        const char *language;
        int year;
    };

    const MetadataCase cases[] = {
        {
            "DE┃ District 9 - 2009.mp4",
            "District 9", "DE", 2009
        },
        {
            "DE┃ Hansel & Gretel_ Witch Hunters (2013).mp4",
            "Hansel & Gretel  Witch Hunters",
            "DE", 2013
        },
        {
            "DE┃ The Hunchback, Soul of Paris - 2026.mp4",
            "The Hunchback, Soul of Paris",
            "DE", 2026
        },
        {
            "DE┃ The Witches of Eastwick - 1987.mp4",
            "The Witches of Eastwick",
            "DE", 1987
        },
        {
            "DE┃ Wild at Heart - 1990.mp4",
            "Wild at Heart", "DE", 1990
        },
        {
            "FR┃ Titanic (1997).mp4",
            "Titanic", "FR", 1997
        },
        {
            "2001 A Space Odyssey.mp4",
            "2001 A Space Odyssey", "", 0
        },
        {
            "Film.MKV",
            "Film", "", 0
        }
    };

    for(const auto &item : cases) {
        const auto metadata =
            ParseVideoMetadata(item.filename);

        assert(metadata.title == item.title);
        assert(metadata.language == item.language);
        assert(metadata.year == item.year);

        std::cout << "METADATA=PASS "
                  << metadata.title << " | "
                  << metadata.year << " | "
                  << metadata.language << "\n";
    }

    std::cout << "METADATA_PARSER=PASS\n";



    const video_fs::path root = argv[1];

    video_fs::create_directories(root / "Filme");
    video_fs::create_directories(root / "Serien");

    std::ofstream(root / "Film.MKV").put('x');
    std::ofstream(root / "Dokument.txt").put('x');
    std::ofstream(root / ".hidden.mp4").put('x');
    std::ofstream(root / "Filme" / "Test.mp4").put('x');

    video_fs::create_directory_symlink(
        "/etc", root / "External");

    video_fs::create_symlink(
        "/etc/passwd", root / "External.mp4");

    VideoBrowser browser;

    assert(browser.Open(root));
    assert(browser.AtRoot());

    auto entries = browser.Entries();

    assert(entries.size() == 3);
    assert(entries[0].title == "Filme");
    assert(entries[1].title == "Serien");
    assert(entries[2].title == "Film.MKV");

    std::cout << "VIDEO_FILTER=PASS\n";
    std::cout << "SYMLINK_FILTER=PASS\n";
    std::cout << "DIRECTORY_SORT=PASS\n";

    std::string uri;

    assert(browser.PlaybackPath(entries[2], uri));
    assert(uri == (root / "Film.MKV").string());

    assert(browser.Enter(entries[0]));
    assert(!browser.AtRoot());

    auto films = browser.Entries();

    assert(films.size() == 1);
    assert(browser.PlaybackPath(films[0], uri));

    assert(browser.Back());
    assert(browser.AtRoot());
    assert(!browser.Back());

    std::cout << "DIRECTORY_NAVIGATION=PASS\n";
    std::cout << "PLAYBACK_PATH=PASS\n";
    std::cout << "ROOT_BOUNDARY=PASS\n";

    VideoEntry outside{"/etc", "External", true};

    assert(!browser.Enter(outside));

    VideoEntry linked{
        root / "External.mp4", "External", false
    };

    assert(!browser.PlaybackPath(linked, uri));

    std::cout << "EXTERNAL_PATH_REJECTED=PASS\n";

    assert(!browser.Open(root / "missing"));

    std::cout << "MISSING_SOURCE=PASS\n";
    std::cout << "VIDEO_BROWSER_TEST=PASS\n";
}
