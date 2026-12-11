#ifndef SUITEOSD_SCRAPER_EPISODE_H
#define SUITEOSD_SCRAPER_EPISODE_H
#include <string>
#include <utility>

namespace suiteosd {
// TVScraper permits null outputs, but its missing-name fallback can write
// through a null name pointer. Supply storage for every output; never display
// its diagnostic name as metadata. Retain the existing fallback on failure.
template <class Video>
void ReadScraperEpisode(Video &video, std::string &overview, int &runtime)
{
    std::string name, episodeOverview, firstAired, imdbId;
    int absoluteNumber = 0, episodeRuntime = 0, voteCount = 0;
    float voteAverage = 0.0f;
    if (video.getEpisode(&name, &episodeOverview, &absoluteNumber, &firstAired,
                         &episodeRuntime, &voteAverage, &voteCount, &imdbId)) {
        if (!episodeOverview.empty()) overview = std::move(episodeOverview);
        if (episodeRuntime > 0) runtime = episodeRuntime;
    }
}
} // namespace suiteosd
#endif
