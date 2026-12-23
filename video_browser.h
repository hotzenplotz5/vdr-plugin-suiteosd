#ifndef SUITEOSD_VIDEO_BROWSER_H
#define SUITEOSD_VIDEO_BROWSER_H

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

namespace suiteosd {

namespace video_fs = std::filesystem;

struct VideoEntry {
    video_fs::path path;
    std::string title;
    bool directory;
};

inline bool IsVideoFile(const video_fs::path &path)
{
    auto ext = path.extension().string();

    std::transform(ext.begin(), ext.end(), ext.begin(),
        [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });

    return ext == ".mkv" ||
           ext == ".mp4" ||
           ext == ".m4v" ||
           ext == ".avi" ||
           ext == ".mov" ||
           ext == ".ts"  ||
           ext == ".m2ts" ||
           ext == ".webm" ||
           ext == ".mpg" ||
           ext == ".mpeg" ||
           ext == ".wmv";
}

class VideoBrowser {
private:
    video_fs::path root_;
    video_fs::path current_;

    bool contained(const video_fs::path &path) const
    {
        if(root_.empty() || path.empty())
            return false;

        auto r = root_.begin();
        auto p = path.begin();

        for(; r != root_.end(); ++r, ++p)
            if(p == path.end() || *r != *p)
                return false;

        return true;
    }

public:
    bool Open(const video_fs::path &root)
    {
        std::error_code ec;

        root_.clear();
        current_.clear();

        auto resolved = video_fs::canonical(root, ec);

        if(ec || !video_fs::is_directory(resolved, ec)
              || ec)
            return false;

        root_ = resolved;
        current_ = root_;

        return true;
    }

    const video_fs::path &Current() const
    {
        return current_;
    }

    bool AtRoot() const
    {
        return current_ == root_;
    }

    bool Back()
    {
        if(AtRoot())
            return false;

        current_ = current_.parent_path();
        return true;
    }

    bool Enter(const VideoEntry &entry)
    {
        if(!entry.directory ||
           entry.path.parent_path() != current_)
            return false;

        std::error_code ec;

        auto st = video_fs::symlink_status(
            entry.path, ec);

        if(ec || !video_fs::is_directory(st))
            return false;

        auto path = video_fs::canonical(entry.path, ec);

        if(ec || !contained(path))
            return false;

        current_ = path;
        return true;
    }

    std::vector<VideoEntry> Entries() const
    {
        std::vector<VideoEntry> result;

        if(current_.empty())
            return result;

        std::error_code ec;

        auto resolved = video_fs::canonical(current_, ec);

        if(ec || !contained(resolved) ||
           resolved != current_)
            return result;

        video_fs::directory_iterator it(current_, ec);
        video_fs::directory_iterator end;

        while(!ec && it != end) {
            std::error_code statusError;

            const auto path = it->path();
            const auto name = path.filename().string();
            const auto st = it->symlink_status(statusError);

            if(!statusError &&
               !name.empty() &&
               name.front() != '.') {

                const bool dir =
                    video_fs::is_directory(st);

                if(dir ||
                   (video_fs::is_regular_file(st) &&
                    IsVideoFile(path))) {
                    result.push_back({path, name, dir});
                }
            }

            it.increment(ec);
        }

        std::sort(result.begin(), result.end(),
            [](const VideoEntry &a,
               const VideoEntry &b) {
                if(a.directory != b.directory)
                    return a.directory > b.directory;

                return a.title < b.title;
            });

        return result;
    }

    bool PlaybackPath(const VideoEntry &entry,
                      std::string &uri) const
    {
        uri.clear();

        if(entry.directory ||
           entry.path.parent_path() != current_ ||
           !IsVideoFile(entry.path))
            return false;

        std::error_code ec;

        auto st = video_fs::symlink_status(
            entry.path, ec);

        if(ec || !video_fs::is_regular_file(st))
            return false;

        auto path = video_fs::canonical(entry.path, ec);

        if(ec || !contained(path) ||
           path != entry.path)
            return false;

        uri = path.string();

        return !uri.empty() && uri.size() < 4096;
    }
};

} // namespace suiteosd
#endif
