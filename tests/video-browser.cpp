#include "../video_browser.h"
#include <cassert>
#include <fstream>
#include <iostream>

using namespace suiteosd;

int main(int argc, char **argv)
{
    assert(argc == 2);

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
