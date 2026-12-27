#include "../core_admin_client.h"
#include "../home_cache.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <cstdlib>
#include <sys/time.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {
struct Request {
    std::string method, path, body;
    std::map<std::string, std::string> headers;
};
std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return char(std::tolower(c));
    });
    return text;
}
Request readRequest(int fd) {
    std::string bytes;
    char buffer[4096];
    size_t bodyStart = std::string::npos;
    while ((bodyStart = bytes.find("\r\n\r\n")) == std::string::npos) {
        const auto n = recv(fd, buffer, sizeof(buffer), 0);
        assert(n > 0);
        bytes.append(buffer, size_t(n));
        assert(bytes.size() < 65536);
    }
    const auto lineEnd = bytes.find("\r\n");
    assert(lineEnd != std::string::npos);
    const std::string first = bytes.substr(0, lineEnd);
    const auto one = first.find(' ');
    const auto two = first.find(' ', one + 1);
    assert(one != std::string::npos && two != std::string::npos);
    Request r;
    r.method = first.substr(0, one);
    r.path = first.substr(one + 1, two - one - 1);
    size_t offset = lineEnd + 2;
    while (offset < bodyStart) {
        const auto end = bytes.find("\r\n", offset);
        assert(end != std::string::npos);
        const auto colon = bytes.find(':', offset);
        if (colon != std::string::npos && colon < end) {
            std::string key = lower(bytes.substr(offset, colon - offset));
            size_t value = colon + 1;
            while (value < end && bytes[value] == ' ') ++value;
            r.headers[key] = bytes.substr(value, end - value);
        }
        offset = end + 2;
    }
    const size_t size = r.headers.count("content-length")
        ? size_t(std::stoul(r.headers["content-length"])) : 0;
    r.body = bytes.substr(bodyStart + 4);
    while (r.body.size() < size) {
        const auto n = recv(fd, buffer, sizeof(buffer), 0);
        assert(n > 0);
        r.body.append(buffer, size_t(n));
    }
    r.body.resize(size);
    return r;
}
void answer(int fd, const std::string &body, const std::string &extra = "",
            int http = 200,const std::string &cacheControl="no-store") {
    const std::string response =
        "HTTP/1.1 " + std::to_string(http) + (http == 204 ? " No Content" : " OK") +
        "\r\nContent-Type: application/json\r\nCache-Control: "+cacheControl+"\r\n" +
        extra + "Content-Length: " + std::to_string(body.size()) +
        "\r\nConnection: close\r\n\r\n" + body;
    const auto sent = send(fd, response.c_str(), response.size(), MSG_NOSIGNAL);
    assert(sent == ssize_t(response.size()));
}
} // namespace

int main() {
    {
    suiteosd::CoreHomePage page;
    suiteosd::CoreHomeCard card;
    card.key="rec_a";card.recording.id=card.key;card.recording.backendId="default";card.title="Film";
    page.cards.push_back(card);page.total=1;page.nextOffset=1;
    auto same=page;
    assert(suiteosd::SameHomePage(page,same));
    same.cards[0].position=30;assert(!suiteosd::SameHomePage(page,same));
    same=page;same.cards[0].recording.id="rec_b";assert(!suiteosd::SameHomePage(page,same));
    same=page;same.cards[0].title="Neu";assert(!suiteosd::SameHomePage(page,same));
    }
    int listenFd = socket(AF_INET, SOCK_STREAM, 0);
    assert(listenFd >= 0);
    sockaddr_in bindTo{};
    bindTo.sin_family = AF_INET;
    bindTo.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bindTo.sin_port = 0;
    assert(bind(listenFd, reinterpret_cast<sockaddr *>(&bindTo), sizeof(bindTo)) == 0);
    assert(listen(listenFd, 2) == 0);
    socklen_t len = sizeof(bindTo);
    assert(getsockname(listenFd, reinterpret_cast<sockaddr *>(&bindTo), &len) == 0);
    const int port = ntohs(bindTo.sin_port);

    std::thread mock([&] {
        const std::vector<std::string> expected = {
            "POST /api/security/browser-sessions",
            "GET /api/v1/backends?limit=100&sort=backendId&order=asc",
            "GET /api/v1/addons/rectools/activation?backendId=default",
            "POST /api/v1/addons/rectools/activation",
            "GET /api/v1/addons/media-tools/encoding?backendId=default",
            "POST /api/v1/addons/media-tools/encoding",
            "GET /api/v1/accounts?limit=100&sort=accountId&order=asc",
            "GET /api/v1/accounts/acct-a",
            "POST /api/v1/accounts/acct-a",
            "GET /api/v1/devices?limit=100",
            "GET /api/v1/devices/dev-a/lifecycle",
            "POST /api/v1/devices/dev-a/lifecycle",
            "GET /api/vdr/recordings/persons/search?backend=default&name=Will%20Smith&limit=3&offset=0",
            "GET /api/search?backend=default&query=J%C3%BCrgen%20%26%20Co&limit=24&offset=24",
            "GET /api/search?backend=default&query=Will%20Smith&limit=3&offset=0",
            "POST /api/media/continue-watching",
            "POST /api/media/recently-watched",
            "GET /api/metadata/genres?backend=default&scope=recordings&locale=de",
            "GET /api/metadata/genres/recordings?backend=default&genre=action&limit=12&offset=0",
            "GET /api/vdr/recordings/folder?backend=default&path=&limit=12&offset=0",
            "GET /api/vdr/recordings/query?backend=default&sort=movieReleaseDate&order=desc&movieReleaseYearFrom=2022&movieReleaseYearTo=2026&limit=12&offset=0",
            "POST /api/security/browser-sessions/logout"
        };
        const std::vector<std::string> bodies = {
            R"({"csrfToken":"csrf-abc","expiresAt":"2099-01-01T00:00:00Z"})",
            R"({"items":[{"backendId":"default","name":"Main","active":true}]})",
            R"({"backendId":"default","revision":5,"desiredEnabled":false})",
            R"({"backendId":"default","revision":6,"desiredEnabled":true})",
            R"({"backendId":"default","revision":"0123456789abcdef","importCrf":23,"shrinkCrf":25,"importPreset":"medium","shrinkPreset":"fast"})",
            R"({"backendId":"default","revision":"fedcba9876543210","importCrf":24,"shrinkCrf":25,"importPreset":"medium","shrinkPreset":"fast"})",
            R"({"items":[{"accountId":"acct-a","displayName":"Admin","active":true}]})",
            R"({"accountId":"acct-a","displayName":"Admin","active":true})",
            R"({"accountId":"acct-a","displayName":"Admin","active":false})",
            R"({"items":[{"deviceId":"dev-a","displayName":"Samsung TV","active":true,"revoked":false}]})",
            R"({"deviceId":"dev-a","active":true,"revoked":false})",
            R"({"deviceId":"dev-a","active":false,"revoked":true})",
            R"({"totalCount":10,"returnedCount":3,"limit":3,"offset":0,"matches":[{"recording":{"id":"33","backendId":"default","backendNativeId":"/video/SciFi/Men in Black 3/2026-01-01.20.15.1-0.rec","title":"SciFi/Men in Black 3","startTime":"1781935980","metadata":{"presentation":{"title":"Men in Black 3","subtitle":"Filmbeschreibung","posterUrl":"/recording-artwork/default/test"},"artwork":{"preferredUrl":"/recording-artwork/default/test"}}},"person":{"source":"tvscraper","originalName":"Will Smith","normalizedName":"will-smith","role":"actor","characterName":"Agent J","providerReference":""}},{"recording":{"id":"17","backendId":"default","backendNativeId":"/video/SciFi/Men in Black/2026-01-01.20.15.1-0.rec","title":"SciFi/Men in Black","startTime":"1781935980","metadata":{"presentation":{"title":"Men in Black","subtitle":"Filmbeschreibung","posterUrl":"/recording-artwork/default/test"},"artwork":{"preferredUrl":"/recording-artwork/default/test"}}},"person":{"source":"tvscraper","originalName":"Will Smith","normalizedName":"will-smith","role":"actor","characterName":"Jay","providerReference":""}},{"recording":{"id":"83","backendId":"default","backendNativeId":"/video/SciFi/Independence Day/2026-01-01.20.15.1-0.rec","title":"SciFi/Independence Day","startTime":"1781935980","metadata":{"presentation":{"title":"Independence Day","subtitle":"Filmbeschreibung","posterUrl":"/recording-artwork/default/test"},"artwork":{"preferredUrl":"/recording-artwork/default/test"}}},"person":{"source":"tvscraper","originalName":"Will Smith","normalizedName":"will-smith","role":"actor","characterName":"Capt. Steven Hiller","providerReference":""}}]})",
            R"({"query":"Jürgen & Co","backendId":"default","status":"ok","limit":24,"offset":24,"recordings":[{"id":"r2","backendId":"default","backendNativeId":"/video/a.rec","title":"Film","matchedPerson":"Jürgen","matchReason":"person"}],"recordingTotal":25,"recordingHasMore":false,"epg":[{"eventId":"7","backendId":"default","channelId":"C-1-2-3","title":"Sendung","matchedPerson":"Jürgen","artwork":{"available":true,"url":"/api/epg/cache/artwork?eventId=7"}}],"epgTotal":30,"epgHasMore":true,"people":[{"name":"Jürgen","role":"actor","recordingCount":25,"epgCount":30}]})",
            R"({"query":"Will Smith","backendId":"default","status":"ready","minimumQueryLength":2,"limit":3,"offset":0,"recordings":[{"id":"191","backendId":"default","backendNativeId":"/video/Drama/Das Streben nach Glück/2026-01-01.20.15.1-0.rec","title":"Das Streben nach Glück","matchedPerson":"Will Smith","matchedRole":"actor","matchReason":"person","artwork":{"available":true,"url":"/api/recordings/metadata/image?kind=preferred"}},{"id":"83","backendId":"default","backendNativeId":"/video/SciFi/Independence Day/2026-01-01.20.15.1-0.rec","title":"SciFi/Independence Day","matchedPerson":"Will Smith","matchedRole":"actor","matchReason":"person"},{"id":"239","backendId":"default","backendNativeId":"/video/Action/Gemini_Man/2026-01-01.20.15.1-0.rec","title":"Gemini Man","matchedPerson":"Will Smith","matchedRole":"actor","matchReason":"person"}],"recordingTotal":9,"recordingHasMore":true,"epg":[{"id":"62892","eventId":"62892","backendId":"default","channelId":"C-1-2-3","channelName":"Warner TV Film HD","title":"Der Staatsfeind Nr. 1","subtitle":"Mit Will Smith","startTime":"1795705200","endTime":"1795713300","matchedPerson":"","matchedRole":"","matchReason":"title","artwork":{"available":false,"url":""}}],"epgTotal":1,"epgHasMore":false,"people":[{"name":"Will Smith","role":"actor","recordingCount":3,"epgCount":0,"image":{"available":true,"url":"/api/recordings/metadata/image?kind=person&index=0"}}],"hasMore":true})",
            R"({"items":[{"backendId":"default","recordingId":"1","backendNativeId":"/video/a.rec","title":"Film A","resumePositionSeconds":3541,"durationKnown":true,"durationSeconds":8716,"recording":{"id":"1","backendId":"default","backendNativeId":"/video/a.rec"}}]})",
            R"({"items":[{"backendId":"default","recordingId":"2","title":"Film B","positionKnown":true,"positionSeconds":25,"completionKnown":true,"completed":false,"recording":{"id":"2","backendId":"default","backendNativeId":"/video/b.rec"}}]})",
            R"({"genres":[{"id":"action","label":"Action","count":395},{"id":"empty","count":0}]})",
            R"({"recordings":[{"id":"1","backendId":"default","backendNativeId":"/video/a.rec","title":"Film A"}],"totalCount":395,"limit":12,"offset":0,"hasMore":true})",
            R"({"backendId":"default","recordingCount":1,"folders":[{"path":"Action","name":"Action","recordingCount":51},{"path":"Film B","name":"Film B","singleRecordingLeaf":true,"singleRecording":{"id":"2","backendId":"default","backendNativeId":"/video/b.rec","title":"Film B"}}],"recordings":[{"id":"1","backendId":"default","backendNativeId":"/video/a.rec","title":"Film A"}]})",
            R"({"recordings":[{"id":"3","backendId":"default","backendNativeId":"/video/c.rec","metadata":{"presentation":{"title":"The Uprising"},"provider":{"contentKind":"movie","releaseDate":"2026-01-01"}}}],"totalCount":1})",
            ""
        };
        for (size_t i = 0; i < expected.size(); ++i) {
            int fd = accept(listenFd, nullptr, nullptr);
            assert(fd >= 0);
            const Request request = readRequest(fd);
            assert(request.method + " " + request.path == expected[i]);
            if (i == 0) {
                assert(request.headers.count("authorization"));
                assert(request.headers.at("authorization").find("Basic ") == 0);
                assert(!request.headers.count("cookie"));
            } else {
                assert(request.headers.count("cookie"));
                assert(request.headers.at("cookie") == "vdr_suite_session=sid-abc");
                assert(!request.headers.count("authorization"));
                if (request.method == "POST") {
                    assert(request.headers.count("x-csrf-token"));
                    assert(request.headers.at("x-csrf-token") == "csrf-abc");
                }
            }
            if (i == 3) {
                assert(request.body.find("\"desiredEnabled\":true") != std::string::npos);
                assert(request.body.find("\"expectedRevision\":5") != std::string::npos);
            }
            if (i == 5) {
                assert(request.body.find("\"revision\":\"0123456789abcdef\"") != std::string::npos);
                assert(request.body.find("\"importCrf\":24") != std::string::npos);
            }
            if (i == 8 || i == 11)
                assert(request.headers.at("if-match") ==
                       (i == 8 ? "\"account-etag\"" : "\"device-etag\""));
            if (i == 8)
                assert(request.body.find("\"active\":false") != std::string::npos);
            if (i == 11) assert(request.body == "{}");
            std::string header;
            if (i == 0)
                header = "Set-Cookie: vdr_suite_session=sid-abc; Path=/; HttpOnly\r\n";
            if (i == 7) header = "ETag: \"account-etag\"\r\n";
            if (i == 10) header = "ETag: \"device-etag\"\r\n";
            answer(fd, bodies[i], header, i == expected.size() - 1 ? 204 : 200);
            close(fd);
        }
        close(listenFd);
    });

    suiteosd::CoreAdminClient client(
        "http://127.0.0.1:" + std::to_string(port));
    assert(!client.authenticated());
    assert(client.login("admin", "test-password").ok);
    assert(client.authenticated());

    std::vector<suiteosd::CoreItem> backends;
    assert(client.backends(backends).ok);
    assert(backends.size() == 1 && backends[0].id == "default");
    suiteosd::CoreAddon addon;
    assert(client.addon("default", addon).ok && !addon.enabled && addon.revision == 5);
    suiteosd::CoreAddon activated;
    assert(client.setAddon(addon, true, activated).ok);
    assert(activated.enabled && activated.revision == 6);

    suiteosd::CoreEncoding encoding;
    assert(client.encoding("default", encoding).ok && encoding.importCrf == 23);
    auto desired = encoding;
    desired.importCrf = 24;
    suiteosd::CoreEncoding saved;
    assert(client.setEncoding(encoding, desired, saved).ok);
    assert(saved.revision == "fedcba9876543210" && saved.importCrf == 24);

    std::vector<suiteosd::CoreItem> accounts;
    assert(client.accounts(accounts).ok && accounts.size() == 1);
    assert(client.changeAccount(accounts[0], "", true, false).ok);

    std::vector<suiteosd::CoreItem> devices;
    assert(client.devices(devices).ok && devices.size() == 1);
    assert(client.revokeDevice(devices[0]).ok);
    suiteosd::CorePersonSearch persons;
    assert(client.recordingPersons("default", "Will Smith", 3, 0, persons).ok);
    assert(persons.total == 10 && persons.recordings.size() == 3);
    assert(persons.limit == 3 && persons.offset == 0);
    assert(persons.recordings[0].title == "Men in Black 3");
    assert(persons.recordings[0].nativeId == "/video/SciFi/Men in Black 3/2026-01-01.20.15.1-0.rec");
    assert(persons.recordings[0].character == "Agent J");
    assert(persons.recordings[0].role == "actor");
    assert(persons.recordings[0].artworkUrl == "/recording-artwork/default/test");
    assert(persons.recordings[1].title == "Men in Black");
    assert(persons.recordings[2].character == "Capt. Steven Hiller");
    suiteosd::CoreGlobalSearch search;
    assert(client.globalSearch("default", "Jürgen & Co", 24, 24, search).ok);
    assert(search.offset == 24 && search.recordingTotal == 25 && search.epgTotal == 30);
    assert(search.recordings[0].matchReason == "person");
    assert(search.epg[0].eventId == "7" && search.epgHasMore);
    assert(search.people[0].recordingCount == 25);
    // Real-host response shapes, reduced fixtures with synthetic native paths.
    // Independent person/global counts and ordering must not be conflated.
    assert(client.globalSearch("default", "Will Smith", 3, 0, search).ok);
    assert(search.status == "ready" && search.recordingTotal == 9 && search.epgTotal == 1);
    assert(search.recordingHasMore && !search.epgHasMore);
    assert(search.recordings.size() == 3 && search.recordings[0].title == "Das Streben nach Glück");
    assert(search.recordings[1].nativeId == persons.recordings[2].nativeId);
    assert(search.recordings[1].title == "SciFi/Independence Day");
    assert(search.epg.size() == 1 && search.epg[0].eventId == "62892");
    assert(search.epg[0].channelName == "Warner TV Film HD" && search.epg[0].matchReason == "title");
    assert(search.people.size() == 1 && search.people[0].recordingCount == 3);
    assert(search.people[0].imageUrl == "/api/recordings/metadata/image?kind=person&index=0");
    assert(persons.total == 10);
    suiteosd::CoreHomePage page;
    using suiteosd::HomeKind;
    assert(client.homePage("default",HomeKind::Continue,"",12,0,2026,page).ok);
    assert(page.cards.size()==1&&page.cards[0].position==3541&&page.cards[0].duration==8716);
    assert(page.cards[0].recording.nativeId=="/video/a.rec");
    assert(client.homePage("default",HomeKind::Recent,"",12,0,2026,page).ok);
    assert(page.cards.size()==1&&page.cards[0].position==25&&!page.cards[0].completed);
    assert(client.homePage("default",HomeKind::Genres,"",12,0,2026,page).ok);
    assert(page.cards.size()==1&&page.cards[0].count==395);
    assert(client.homePage("default",HomeKind::Genre,"action",12,0,2026,page).ok);
    assert(page.total==395&&page.hasMore&&page.nextOffset==1);
    assert(client.homePage("default",HomeKind::Folders,"",12,0,2026,page).ok);
    assert(page.cards.size()==2&&page.cards[0].title=="Hauptverzeichnis"&&page.cards[0].count==2);
    assert(page.cards[1].count==51);
    assert(client.homePage("default",HomeKind::Movies,"",12,0,2026,page).ok);
    assert(page.cards.size()==1&&page.cards[0].subtitle=="2026"&&page.cards[0].title=="The Uprising");
    client.logout();
    assert(!client.authenticated());
    mock.join();

    // A real AF_UNIX request carries no Basic auth, Cookie or CSRF token.
    char directory[]="/tmp/suiteosd-http-XXXXXX";
    assert(mkdtemp(directory));
    const std::string socketPath=std::string(directory)+"/core.sock";
    const int localFd=socket(AF_UNIX,SOCK_STREAM,0);
    assert(localFd>=0);
    sockaddr_un localAddress{};
    localAddress.sun_family=AF_UNIX;
    assert(socketPath.size()<sizeof(localAddress.sun_path));
    std::strcpy(localAddress.sun_path,socketPath.c_str());
    assert(bind(localFd,reinterpret_cast<sockaddr*>(&localAddress),sizeof(localAddress))==0);
    assert(listen(localFd,2)==0);
    std::thread localMock([&]{
        const int fd=accept(localFd,nullptr,nullptr);assert(fd>=0);
        const auto request=readRequest(fd);
        assert(request.method=="GET");
        assert(request.path=="/api/search?backend=default&query=Will%20Smith&limit=20&offset=0");
        assert(!request.headers.count("authorization"));
        assert(!request.headers.count("cookie"));
        assert(!request.headers.count("x-csrf-token"));
        answer(fd,R"({"query":"Will Smith","backendId":"default","status":"ready","recordings":[],"epg":[],"people":[],"recordingTotal":0,"epgTotal":0,"limit":20,"offset":0})");
        close(fd);close(localFd);
    });
    suiteosd::CoreAdminClient native("http://localhost",socketPath);
    native.setOrigin("https://suite.example.invalid");
    suiteosd::CoreGlobalSearch nativeResult;
    assert(native.globalSearch("default","Will Smith",20,0,nativeResult).ok);
    assert(nativeResult.status=="ready"&&!native.authenticated());
    localMock.join();
    unlink(socketPath.c_str());rmdir(directory);
    assert(!native.globalSearch("default","Will Smith",20,0,nativeResult).ok);

    // Pairing uses the public bootstrap token, then only the Device header.
    const int pairFd=socket(AF_INET, SOCK_STREAM, 0);
    assert(pairFd>=0);
    bindTo.sin_port=0;
    assert(bind(pairFd,reinterpret_cast<sockaddr*>(&bindTo),sizeof(bindTo))==0);
    assert(listen(pairFd,2)==0);
    len=sizeof(bindTo);
    assert(getsockname(pairFd,reinterpret_cast<sockaddr*>(&bindTo),&len)==0);
    std::thread pairMock([&]{
        for(int i=0;i<106;++i){
            const int fd=accept(pairFd,nullptr,nullptr);assert(fd>=0);
            const auto req=readRequest(fd);
            assert(!req.headers.count("cookie")&&!req.headers.count("x-csrf-token"));
            if(i==0){
                assert(req.method=="POST"&&req.path=="/api/v1/device-pairings");
                assert(req.body.find("suiteosd")!=std::string::npos);
                assert(!req.headers.count("authorization"));
                answer(fd,R"({"pairingRequestId":"pair-a","userCode":"ABCD","pairingToken":"token-a","status":"pending","pollIntervalSeconds":3,"expiresAt":"2026-11-26T19:47:45Z"})","",201);
            }else if(i>=1&&i<=3){
                assert(req.headers.at("x-vdr-suite-pairing-token")=="token-a");
                assert(!req.headers.count("authorization"));
                if(i<=2){
                    assert(req.method=="GET"&&req.path=="/api/v1/device-pairings/pair-a");
                    answer(fd,i==1?R"({"status":"pending","pollIntervalSeconds":4})":R"({"status":"approved"})");
                }else{
                    assert(req.method=="POST"&&req.path=="/api/v1/device-pairings/pair-a/credential"&&req.body.empty());
                    answer(fd,R"({"deviceId":"device-a","credentialId":"cred-a","credentialSecret":"secret-a"})","",201);
                }
            }else{
                assert(req.method==((i==44||i==45||i==46||i==48||i==49||i==50||i==51||i==53||i==56||i==57||(i>=74&&i<=78))?"POST":"GET"));
                assert(req.headers.at("authorization")=="VDR-Suite-Device cred-a.secret-a");
                assert(!req.headers.count("x-vdr-suite-pairing-token"));
                if(i<7){
                    assert(req.path=="/api/v1");
                    answer(fd,R"({"authentication":{"authenticated":true}})");
                }else if(i==7){
                    assert(req.path=="/api/v1/search/recordings?backendId=default&query=Will%20Smith&limit=20&offset=0");
                    answer(fd,R"({"items":[{"kind":"recording","backendId":"default","recordingId":"rec_0123456789abcdef0123456789abcdef","title":"I, Robot"}],"page":{"offset":0,"limit":20,"totalCount":11,"hasMore":false}})");
                }else if(i==8){
                    assert(req.path=="/api/v1/recordings/rec_0123456789abcdef0123456789abcdef?backendId=default");
                    answer(fd,R"({"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"default","description":"Film","durationKnown":true,"durationSeconds":9120,"sizeMb":4096,"metadata":{"state":"available","settled":true,"source":"manual","providerTitle":"Papillon","collectionName":"Papillon-Reihe","statusText":"Released","absoluteEpisodeNumber":7,"voteCount":123,"productionCountries":["Frankreich"],"networks":["Arte"],"releaseDate":"1973-12-16","originalTitle":"Papillon original","tagline":"Fixture tagline","providerRuntimeMinutes":151,"genres":["Drama"],"people":[{"name":"Steve McQueen","role":"actor","characterName":"Henri Charrière","image":{"available":true,"artworkId":"dddddddddddddddddddddddddddddddd","url":"https://ignored.invalid/person"}}],"preferredArtwork":{"available":true,"artworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","width":720,"height":1080,"url":"https://ignored.invalid/poster"},"images":[{"orientation":"landscape","image":{"available":true,"artworkId":"cccccccccccccccccccccccccccccccc","width":1920,"height":1080}},{"orientation":"portrait","image":{"available":true,"artworkId":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}}]}})");
                }else if(i==9){
                    assert(req.path=="/api/v1/search/epg?backendId=default&query=Hobbit&limit=20&offset=20");
                    answer(fd,R"({"items":[{"kind":"epg","backendId":"default","eventId":"evt-a","channelId":"channel-a","title":"Young Sheldon","subtitle":"Hobbit","startTime":"2026-11-26T20:00:00Z","endTime":"2026-11-26T20:30:00Z"}],"page":{"offset":20,"limit":20,"totalCount":21,"hasMore":false}})");
                }else if(i==10){
                    assert(req.path=="/api/v1/search/recordings?backendId=default&query=Ewan%20McGregor&limit=20&offset=0");
                    answer(fd,R"({"code":"permission_denied"})","",403);
                }else if(i==11||i==13){
                    assert(req.path=="/api/v1/search/recordings?backendId=default&query=Will%20Smith&limit=20&offset=0");
                    answer(fd,R"({"personProjectionVersion":1,"items":[{"kind":"recording","backendId":"default","recordingId":"rec_0123456789abcdef0123456789abcdef","title":"I, Robot","artworkAvailable":true,"preferredArtworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","personPortrait":{"recordingId":"rec_22222222222222222222222222222222","artworkId":"dddddddddddddddddddddddddddddddd"},"matchedPerson":"Will Smith","matchedRole":"actor","personKey":"will smith\nactor"}],"page":{"offset":0,"limit":20,"totalCount":1,"hasMore":false}})");
                }else if(i==12||i==14){
                    assert(req.path=="/api/v1/search/epg?backendId=default&query=Will%20Smith&limit=20&offset=0");
                    if(i==14)answer(fd,R"({"code":"permission_denied"})","",403);
                    else answer(fd,R"({"personProjectionVersion":1,"items":[{"kind":"epg","backendId":"default","eventId":"evt-a","channelId":"channel-a","title":"Film","artworkAvailable":true,"startTime":"2026-11-26T20:00:00Z","endTime":"2026-11-26T20:30:00Z","matchedPerson":"Will Smith","matchedRole":"actor","personKey":"will smith\nactor"}],"page":{"offset":0,"limit":20,"totalCount":1,"hasMore":false}})");
                }else if(i==15){
                    assert(req.path=="/api/v1/recordings/rec_0123456789abcdef0123456789abcdef/artwork?backendId=default");
                    answer(fd,R"({"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"default","items":[{"artworkId":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","kind":"fanart"},{"artworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","kind":"poster","url":"https://example.invalid/ignored"}]})");
                }else if(i==16){
                    assert(req.path=="/api/v1/recordings/rec_0123456789abcdef0123456789abcdef/artwork/bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb?backendId=default");
                    assert(req.headers.at("accept")=="image/png, image/jpeg, image/webp");
                    answer(fd,std::string("PNG\0test",8),"",200,"private, max-age=300");
                }else if(i==17){
                    assert(req.path=="/api/v1/recordings/rec_0123456789abcdef0123456789abcdef/artwork?backendId=default");
                    answer(fd,R"({"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"default","items":[{"artworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","kind":"poster"}]})");
                }else if(i==18){
                    assert(req.path=="/api/v1/recordings/rec_0123456789abcdef0123456789abcdef/artwork?backendId=default");
                    answer(fd,R"({"code":"permission_denied"})","",403);
                }else if(i==19||i==29){
                    assert(req.path=="/api/v1/events?backendId=default&domain=recordings");
                    assert(req.headers.at("accept")=="text/event-stream");
                    const std::string body="event: hello\ndata: {\"backendId\":\"default\",\"daemonEpoch\":\"daemon_test\",\"subscriptionSequence\":0,\"authorizedDomains\":[\"recordings\"]}\n\n"
                        "event: update\ndata: {\"backendId\":\"default\",\"daemonEpoch\":\"daemon_test\",\"subscriptionSequence\":1,\"changedDomains\":[\"recordings\"]}\n\n";
                    std::string updated=body;
                    if(i==29){
                        std::size_t pos=0;
                        while((pos=updated.find("daemon_test",pos))!=std::string::npos){
                            updated.replace(pos,11,"daemon_updated");pos+=14;
                        }
                    }
                    const std::string response="HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nConnection: close\r\n\r\n"+updated;
                    assert(send(fd,response.data(),response.size(),MSG_NOSIGNAL)==ssize_t(response.size()));
                }else if(i==32||i==33){
                    const std::string asset(32,i==32?'b':'c');
                    assert(req.path=="/api/v1/recordings/rec_0123456789abcdef0123456789abcdef/artwork/"+asset+"?backendId=default");
                    answer(fd,i==32?"direct poster":"direct fanart","",200,"private, max-age=300");
                }else if(i==34){
                    assert(req.path=="/api/v1/recordings?backendId=default&view=folders&limit=6&offset=0&nativeMatch=1");
                    answer(fd,R"({"items":[{"kind":"folder","folderId":"folder-a","name":"Action","recordingCount":5,"representativeRecording":{"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"default","preferredArtworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"}},{"kind":"folder","folderId":"folder-b","name":"Other","recordingCount":2,"representativeRecording":{"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"other","preferredArtworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"}}],"page":{"offset":0,"limit":6,"totalCount":2,"hasMore":false}})");

                }else if(i==35){
                    assert(req.path=="/api/v1/genres/recordings?backendId=default&genreId=series&limit=100&offset=0&locale=de&nativeMatch=1");
                    answer(fd,R"({"items":[{"recordingId":"rec_11111111111111111111111111111111","backendId":"default","title":"B","nativeMatchProof":"dc9f3efad316d435b0cdb746563481f9974eb7f81c56ba6a38f86c459a2816fa","seriesCoverArtworkId":"sc1_cccccccccccccccccccccccccccccccc","seriesCoverGroupKey":"sg1_dddddddddddddddddddddddddddddddd","cardMetadata":{"mediaType":"series","title":"Serie A","episodeName":"Zwei","seasonNumber":1,"episodeNumber":2},"seriesGrouping":{"groupKey":"sg1_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","folderTitle":"Serie A","nativeMetadataAvailable":true}},{"recordingId":"rec_22222222222222222222222222222222","backendId":"default","title":"A","preferredArtworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","seriesCoverArtworkId":"sc1_eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee","seriesCoverGroupKey":"sg1_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","cardMetadata":{"mediaType":"series","title":"Serie A","episodeName":"Eins","seasonNumber":1,"episodeNumber":1},"seriesGrouping":{"groupKey":"sg1_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","folderTitle":"Serie A","nativeMetadataAvailable":true}},{"recordingId":"rec_33333333333333333333333333333333","backendId":"default","title":"Special","cardMetadata":{"mediaType":"series","title":"Serie A","episodeName":"Special","seasonNumber":1,"episodeNumber":3},"seriesGrouping":{"groupKey":"sg1_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","folderTitle":"Serie A","nativeMetadataAvailable":true},"seriesHierarchyOverride":{"available":true,"groupType":"special","groupLabel":"Extras","episodeStart":1,"episodeEnd":2,"sortOrder":500}},{"recordingId":"rec_44444444444444444444444444444444","backendId":"default","title":"C","seriesGrouping":{"groupKey":"sg1_bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","folderTitle":"Serie B"}}],"page":{"offset":0,"limit":100,"totalCount":4,"hasMore":false}})","X-VDR-Suite-Home-Backend: default\r\nX-VDR-Suite-Home-Recording-Scope: vsr-"+std::string(64,'a')+"\r\n");

                }else if(i==36){
                    assert(req.path=="/api/v1/genres?backendId=default&limit=30&offset=0&locale=de");
                    answer(fd,R"({"items":[{"genreId":"action","label":"Action","count":4,"displayOrder":2},{"genreId":"drama","label":"Drama","count":2,"displayOrder":0},{"genreId":"empty","label":"Leer","count":0,"displayOrder":1}],"page":{"offset":0,"limit":30,"totalCount":3,"hasMore":false}})","X-VDR-Suite-Home-Backend: default\r\nX-VDR-Suite-Home-Recording-Scope: vsr-"+std::string(64,'a')+"\r\n");
                }else if(i==37){
                    assert(req.path=="/api/v1/recordings?backendId=default&view=folders&limit=100&offset=0&nativeMatch=1");
                    answer(fd,R"({"items":[{"kind":"folder","folderId":"folder-a","name":"Action","recordingCount":5},{"kind":"recording","recordingId":"rec_11111111111111111111111111111111","backendId":"default","title":"A"},{"kind":"recording","recordingId":"rec_22222222222222222222222222222222","backendId":"default","title":"B"}],"page":{"offset":0,"limit":100,"totalCount":3,"hasMore":false}})","X-VDR-Suite-Home-Backend: default\r\nX-VDR-Suite-Home-Recording-Scope: vsr-"+std::string(64,'a')+"\r\n");

                }else if(i==38||i==39){
                    const int offset=i==38?0:1;
                    assert(req.path=="/api/v1/recordings?backendId=default&view=folders&limit=100&offset="+std::to_string(offset)+"&nativeMatch=1");
                    answer(fd,"{\"items\":[{\"kind\":\"recording\",\"recordingId\":\"rec_11111111111111111111111111111111\",\"backendId\":\"default\",\"title\":\"A\"}],\"page\":{\"offset\":"+std::to_string(offset)+",\"limit\":100,\"totalCount\":1000,\"hasMore\":true}}");

                }else if(i==42){
                    assert(req.path=="/api/v1/recordings/rec_22222222222222222222222222222222/artwork/sc1_eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee?backendId=default&variant=home");
                    answer(fd,"manual series cover","",200,"no-store");
                }else if(i>=43&&i<=46){
                    const std::string route="/api/v1/backends/default/recordings/metadata/genre";
                    assert(req.path==(i==43?route+"?recordingId=rec_0123456789abcdef0123456789abcdef":route));
                    if(i!=43){
                        assert(req.body.find("rec_0123456789abcdef0123456789abcdef")!=std::string::npos);
                        assert(req.body.find("resourceKey")==std::string::npos);
                        assert(req.body.find(i==45?"\"genreId\":\"\"":"\"genreId\":\"drama\"")!=std::string::npos);
                    }
                    if(i==46)answer(fd,R"({"code":"permission_denied"})","",403);
                    else answer(fd,std::string(R"({"backendId":"default","recordingId":"rec_0123456789abcdef0123456789abcdef","selectedGenreId":")")+
                        (i==44?"drama":"")+R"(","genres":[{"id":"drama","label":"Drama"}]})");
                }else if(i>=47&&i<=54){
                    const std::string base="/api/v1/backends/default/recordings/metadata/";
                    const std::string id="rec_0123456789abcdef0123456789abcdef";
                    if(i==47||i==52||i==54){
                        assert(req.path==base+"manual?recordingId="+id);
                        answer(fd,i==52?R"({"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"default","found":true,"providerId":"tmdb","externalNamespace":"tv-episode","externalId":"42","mediaType":"episode","title":"Pilot","seasonNumber":1,"episodeNumber":1,"revision":1})":
                            R"({"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"default","found":false})");
                    }else if(i==48){
                        assert(req.path==base+"search"&&req.body.find("\"kind\":\"series\"")!=std::string::npos);
                        answer(fd,R"({"count":1,"truncated":false,"candidates":[{"kind":"series","providerId":"tmdb","externalNamespace":"tv","externalId":"11","title":"Serie","seasonNumber":0,"episodeNumber":0}]})");
                    }else if(i==49){
                        assert(req.path==base+"seasons"&&req.body.find("\"seriesExternalId\":\"11\"")!=std::string::npos);
                        answer(fd,R"({"count":1,"truncated":false,"candidates":[{"kind":"season","providerId":"tmdb","externalNamespace":"tv-season","externalId":"12","parentExternalId":"11","title":"Staffel 1","seasonNumber":1,"episodeNumber":0}]})");
                    }else if(i==50){
                        assert(req.path==base+"episodes"&&req.body.find("\"seasonNumber\":1")!=std::string::npos);
                        answer(fd,R"({"count":1,"truncated":false,"candidates":[{"kind":"episode","providerId":"tmdb","externalNamespace":"tv-episode","externalId":"42","parentExternalId":"11","title":"Pilot","seasonNumber":1,"episodeNumber":1}]})");
                    }else if(i==51){
                        assert(req.path==base+"assign"&&req.body.find("\"expectedRevision\":0")!=std::string::npos);
                        assert(req.body.find("\"seriesTitle\":\"Serie\"")!=std::string::npos&&req.body.find(id)!=std::string::npos);
                        answer(fd,R"({"found":true,"revision":1})");
                    }else{
                        assert(req.path==base+"withdraw"&&req.body.find("\"expectedRevision\":1")!=std::string::npos);
                        answer(fd,R"({"found":true,"relationshipLocked":false,"revision":2})");
                    }
                }else if(i>=55&&i<=57){
                    if(i==55){
                        assert(req.path=="/api/v1/genres/recordings?backendId=default&genreId=series&limit=100&offset=0&locale=de&nativeMatch=1");
                        answer(fd,R"({"items":[{"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"default","title":"Pilot","cardMetadata":{"mediaType":"series","title":"Serie","seasonNumber":1,"episodeNumber":2},"seriesGrouping":{"groupKey":"sg1_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","folderTitle":"Serie"},"seriesHierarchyOverride":{"available":true,"groupType":"special","groupLabel":"Extras","episodeStart":1,"episodeEnd":2,"sortOrder":500,"revision":3}}],"page":{"offset":0,"limit":100,"totalCount":1,"hasMore":false}})");
                    }else{
                        assert(req.path=="/api/v1/backends/default/recordings/series-hierarchy");
                        assert(req.body.find("\"expectedRevision\":"+std::to_string(i==56?3:4))!=std::string::npos);
                        answer(fd,i==56?R"({"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"default","available":true,"groupType":"season","groupLabel":"","seasonNumber":2,"episodeStart":3,"episodeEnd":0,"sortOrder":0,"revision":4})":
                            R"({"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"default","available":false})");
                    }
                }else if(i>=58&&i<=60){
                    if(i==58||i==60){
                        assert(req.path=="/api/v1/recordings/rec_44444444444444444444444444444444?backendId=default");
                        if(i==60)answer(fd,R"({"code":"permission_denied"})","",403);
                        else answer(fd,R"({"recordingId":"rec_44444444444444444444444444444444","backendId":"default","title":"C","metadata":{"state":"available","contentKind":"series-episode","source":"restfulapi-scraper-bridge","seriesTitle":"The Knick","episodeTitle":"C","images":[{"orientation":"portrait","image":{"available":true,"artworkId":"ffffffffffffffffffffffffffffffff"}}]}})");
                    }else{
                        assert(req.path=="/api/v1/recordings/rec_22222222222222222222222222222222?backendId=default");
                        answer(fd,R"({"recordingId":"rec_22222222222222222222222222222222","backendId":"default","title":"Eins","metadata":{"state":"available","contentKind":"series-episode","source":"restfulapi-scraper-bridge","seriesTitle":"Serie A korrigiert","episodeTitle":"Eins","preferredArtwork":{"available":true,"artworkId":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","width":720,"height":1080}}})");
                    }
                }else if(i==61||i==62){
                    assert(req.path=="/api/v1/epg/artwork?backendId=default&channelId=S19.2E-1-2-3&eventId=42&variant=home");
                    assert(req.headers.at("accept")=="image/png, image/jpeg, image/webp");
                    if(i==61)answer(fd,"epg preview","",200,"no-store");
                    else answer(fd,R"({"code":"permission_denied"})","",403);
                }else if(i==63){
                    assert(req.path=="/api/v1/epg/preferred-artwork?backendId=default&channelId=S19.2E-1-2-3&eventId=42&variant=home");
                    answer(fd,"preferred epg preview","",200,"no-store");
                }else if(i==64){
                    assert(req.path=="/api/v1/recordings?backendId=default&view=movies&movieReleaseYearFrom=2022&movieReleaseYearTo=2026&limit=5&offset=0&nativeMatch=1");
                    answer(fd,R"JSON({"items":[{"kind":"recording","recordingId":"rec_11111111111111111111111111111111","backendId":"default","title":"Teil eins","nativeMatchProof":"dc9f3efad316d435b0cdb746563481f9974eb7f81c56ba6a38f86c459a2816fa","movieCollection":{"groupKey":"mc1_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","title":"Filmreihe"}},{"kind":"recording","recordingId":"rec_22222222222222222222222222222222","backendId":"default","title":"Teil zwei","preferredArtworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","movieCollection":{"groupKey":"mc1_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","title":"Filmreihe"}},{"kind":"recording","recordingId":"rec_33333333333333333333333333333333","backendId":"default","title":"Andere Reihe","movieCollection":{"groupKey":"mc1_bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","title":"Filmreihe"}},{"kind":"recording","recordingId":"rec_44444444444444444444444444444444","backendId":"default","title":"DE - Einzelfilm (2024)","nativeMatchProof":"46db45b11150fa36cd6f9372db48dd9dcbcdedc441a93d9d47ca9c141461f7d1","cardMetadata":{"mediaType":"movie","title":"Einzelfilm"}},{"kind":"recording","recordingId":"rec_55555555555555555555555555555555","backendId":"default","title":"Ungültige optionale Gruppe","movieCollection":{"groupKey":"invalid","title":"Nicht gruppieren"}}],"page":{"offset":0,"limit":5,"totalCount":6,"hasMore":true}})JSON","X-VDR-Suite-Home-Backend: default\r\nX-VDR-Suite-Home-Recording-Scope: vsr-"+std::string(64,'a')+"\r\n",200,"private, no-store");
                }else if(i>=65&&i<=67){
                    const std::string groupRoute="/api/v1/recordings?backendId=default&view=movie-collection&movieCollectionOf=rec_22222222222222222222222222222222&movieCollectionKey=mc1_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa&limit=1&offset=";
                    assert(req.path==groupRoute+(i==66?"1":"0")+"&nativeMatch=1");
                    if(i==67)answer(fd,R"({"code":"permission_denied"})","",403);
                    else if(i==65)answer(fd,R"({"items":[{"kind":"recording","recordingId":"rec_11111111111111111111111111111111","backendId":"default","title":"Teil eins","nativeMatchProof":"dc9f3efad316d435b0cdb746563481f9974eb7f81c56ba6a38f86c459a2816fa","movieCollection":{"groupKey":"mc1_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","title":"Filmreihe"}}],"page":{"offset":0,"limit":1,"totalCount":2,"hasMore":true}})","X-VDR-Suite-Home-Backend: other\r\nX-VDR-Suite-Home-Recording-Scope: vsr-"+std::string(64,'a')+"\r\n");
                    else answer(fd,R"({"items":[{"kind":"recording","recordingId":"rec_22222222222222222222222222222222","backendId":"default","title":"Teil zwei","nativeMatchProof":"19dd1038feb7a65fcf63fab89d9c8ffb71ddea637422632910ccdfe4b77bc14c","movieCollection":{"groupKey":"mc1_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","title":"Filmreihe"}}],"page":{"offset":1,"limit":1,"totalCount":2,"hasMore":false}})","X-VDR-Suite-Home-Backend: default\r\nX-VDR-Suite-Home-Recording-Scope: vsr-"+std::string(64,'a')+"\r\nX-VDR-Suite-Home-Recording-Scope: vsr-"+std::string(64,'a')+"\r\n");
                }else if(i>=68&&i<=73){
                    assert(req.method=="GET"&&req.body.empty());
                    assert(req.path=="/api/v1/recording-playback-sessions/progress?backendId=default&recordingId=rec_0123456789abcdef0123456789abcdef");
                    if(i==68)answer(fd,R"({"backendId":"default","recordingId":"rec_0123456789abcdef0123456789abcdef","hasProgress":true,"positionSeconds":120,"revision":7,"playbackAccountRevision":3,"durationSeconds":3600,"resumeSupport":"profile_dependent"})");
                    else if(i==69)answer(fd,R"({"backendId":"default","recordingId":"rec_0123456789abcdef0123456789abcdef","hasProgress":false,"positionSeconds":0,"revision":8,"durationSeconds":null,"resumeSupport":"profile_dependent"})");
                    else if(i==70)answer(fd,R"({"backendId":"other","recordingId":"rec_0123456789abcdef0123456789abcdef","hasProgress":true,"positionSeconds":30,"revision":9,"durationSeconds":3600})");
                    else if(i==71)answer(fd,R"({"backendId":"default","recordingId":"rec_0123456789abcdef0123456789abcdef","hasProgress":true,"positionSeconds":0,"revision":9,"durationSeconds":3600})");
                    else if(i==72)answer(fd,R"({"backendId":"default","recordingId":"rec_0123456789abcdef0123456789abcdef","hasProgress":true,"positionSeconds":30,"revision":9,"playbackAccountRevision":null,"durationSeconds":3600})");
                    else answer(fd,R"({"code":"permission_denied"})","",403);
                }else if(i>=74&&i<=78){
                    assert(req.method=="POST"&&req.path=="/api/v1/recording-playback-sessions/progress");
                    assert(req.body.find("\"backendId\":\"default\"")!=std::string::npos);
                    assert(req.body.find("\"recordingId\":\"rec_0123456789abcdef0123456789abcdef\"")!=std::string::npos);
                    assert(req.body.find("\"expectedRevision\":7")!=std::string::npos);
                    assert(req.body.find("\"playbackAccountRevision\":3")!=std::string::npos);
                    assert(req.body.find("\"nativeDurationSeconds\":3600")!=std::string::npos);
                    assert(req.body.find(i>=77?"\"positionSeconds\":3600":"\"positionSeconds\":240")!=std::string::npos);
                    assert(req.body.find("sessionId")==std::string::npos&&req.body.find("nativeId")==std::string::npos);
                    if(i==74)answer(fd,R"({"backendId":"default","recordingId":"rec_0123456789abcdef0123456789abcdef","positionSeconds":240,"hasProgress":true,"revision":8,"replayed":false})");
                    else if(i==75)answer(fd,R"({"error":{"code":"recording_progress_revision_conflict"}})","",409);
                    else if(i==76)answer(fd,R"({"backendId":"default","recordingId":"rec_0123456789abcdef0123456789abcdef","positionSeconds":240,"hasProgress":true,"revision":9,"replayed":false})");
                    else if(i==77)answer(fd,R"({"backendId":"default","recordingId":"rec_0123456789abcdef0123456789abcdef","positionSeconds":0,"hasProgress":false,"revision":8,"replayed":false})");
                    else answer(fd,R"({"backendId":"default","recordingId":"rec_0123456789abcdef0123456789abcdef","positionSeconds":0,"hasProgress":true,"revision":8,"replayed":false})");
                }else if(i>=94){
                    const std::string recRoute="/api/v1/recordings?backendId=default&view=";
                    const std::string genreRoute="/api/v1/genres/recordings?backendId=default&genreId=action&limit=6&offset=0&locale=de";
                    const std::string pagination="&limit=6&offset=0";
                    if(i==94||i==95||i==96){
                        const auto route=i==94?recRoute+"new"+pagination:i==95?genreRoute:recRoute+"folders"+pagination;
                        assert(req.path==route+"&nativeMatch=1");
                        answer(fd,R"NP({"items":[{"recordingId":"rec_11111111111111111111111111111111","backendId":"default","kind":"recording","title":"Same title","preferredArtworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","cardMetadata":{"title":"Same title","episodeName":"Pilot","seasonNumber":2,"episodeNumber":3},"nativeMatchProof":"dc9f3efad316d435b0cdb746563481f9974eb7f81c56ba6a38f86c459a2816fa"},{"recordingId":"rec_22222222222222222222222222222222","backendId":"default","kind":"recording","title":"Same title","preferredArtworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","cardMetadata":{"title":"Same title","episodeName":"Pilot","seasonNumber":2,"episodeNumber":3},"nativeMatchProof":"19dd1038feb7a65fcf63fab89d9c8ffb71ddea637422632910ccdfe4b77bc14c"}],"page":{"offset":0,"limit":6,"totalCount":2,"hasMore":false}})NP");
                    }else if(i==97){
                        assert(req.path==genreRoute+"&nativeMatch=1");
                        answer(fd,R"NP({"items":[{"recordingId":"rec_11111111111111111111111111111111","backendId":"default","kind":"recording","title":"Bad","preferredArtworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","cardMetadata":{"title":"Bad","episodeName":"Pilot","seasonNumber":2,"episodeNumber":3},"nativeMatchProof":"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"},{"recordingId":"rec_22222222222222222222222222222222","backendId":"default","kind":"recording","title":"Wrong type","preferredArtworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","cardMetadata":{"title":"Wrong type","episodeName":"Pilot","seasonNumber":2,"episodeNumber":3},"nativeMatchProof":123},{"recordingId":"rec_44444444444444444444444444444444","backendId":"default","kind":"recording","title":"Wrong identity","preferredArtworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","cardMetadata":{"title":"Wrong identity","episodeName":"Pilot","seasonNumber":2,"episodeNumber":3},"nativeMatchProof":"dc9f3efad316d435b0cdb746563481f9974eb7f81c56ba6a38f86c459a2816fa"}],"page":{"offset":0,"limit":6,"totalCount":3,"hasMore":false}})NP");
                    }else if(i==98||i==100){
                        assert(req.path=="/api/v1/recordings/rec_11111111111111111111111111111111?backendId=default&nativeMatch=1");
                        if(i==98)answer(fd,R"NP({"recordingId":"rec_11111111111111111111111111111111","backendId":"default","title":"Old detail","nativeMatchProof":"dc9f3efad316d435b0cdb746563481f9974eb7f81c56ba6a38f86c459a2816fa"})NP");
                        else answer(fd,R"({"code":"permission_denied"})","",403);
                    }else if(i==99){
                        assert(req.path=="/api/v1/recordings/rec_44444444444444444444444444444444?backendId=default&nativeMatch=1");
                        answer(fd,R"({"code":"not_found"})","",404);
                    }else if(i==101){
                        assert(req.path==genreRoute+"&nativeMatch=1");
                        answer(fd,R"({"code":"invalid_request"})","",400);
                    }else if(i==102||i==103){
                        assert(req.path==genreRoute);
                        answer(fd,R"NP({"items":[{"recordingId":"rec_11111111111111111111111111111111","backendId":"default","kind":"recording","title":"Old","preferredArtworkId":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","cardMetadata":{"title":"Old","episodeName":"Pilot","seasonNumber":2,"episodeNumber":3}}],"page":{"offset":0,"limit":6,"totalCount":1,"hasMore":false}})NP");
                    }else if(i==104||i==105){
                        assert(req.path==genreRoute+"&nativeMatch=1");
                        answer(fd,R"({"code":"permission_denied"})","",i==104?403:401);
                    }else{
                        assert(false);
                    }
                }else if(i>=88){
                    const int offset=(i-88)%2;
                    assert(req.path=="/api/v1/genres?backendId=default&limit=30&offset="+std::to_string(offset)+"&locale=de");
                    const std::string id=offset?"drama":"action";
                    const std::string body="{\"items\":[{\"genreId\":\""+id+"\",\"label\":\""+id+
                        "\",\"count\":1}],\"page\":{\"offset\":"+std::to_string(offset)+
                        ",\"limit\":30,\"totalCount\":2,\"hasMore\":"+(offset?"false":"true")+"}}";
                    const std::string headers=i==93?"":"X-VDR-Suite-Home-Backend: default\r\nX-VDR-Suite-Home-Recording-Scope: vsr-"+
                        std::string(64,i==91?'b':'a')+"\r\n";
                    answer(fd,body,headers);
                }else if(i>=84){
                    assert(req.path=="/api/v1/backends/default/metadata/artwork?externalNamespace=movie&externalId=13&posterReference=%2Fcover.jpg");
                    if(i==84)answer(fd,"candidate","",200,"private, max-age=600");
                    else if(i==85)answer(fd,"candidate","",200,"private, max-age=300, no-store");
                    else if(i==86)answer(fd,"candidate","",200,"max-age=300");
                    else answer(fd,R"({"code":"permission_denied"})","",403,"private, max-age=300");
                }else if(i>=79){
                    const std::string base="/api/v1/addons/music/history?backendId=default&limit=9";
                    if(i==81){
                        assert(req.path=="/api/v1/addons/music/artwork?backendId=default&trackId=9223372036854775806");
                        answer(fd,"music-cover");
                    }else{
                        assert(req.path==base+(i==80?"&nativeMatchTrackId=9223372036854775806":""));
                        if(i==83)answer(fd,R"({"code":"permission_denied"})","",403);
                        else if(i==82)answer(fd,R"({"backendId":"other","enabled":true,"playbackMode":"local","items":[]})");
                        else answer(fd,R"({"backendId":"default","enabled":true,"playbackMode":"local","items":[{"trackId":"9223372036854775806","title":"First","artist":"Artist","album":"Album","albumArtist":"Artist","albumId":"a1.alias.album.artist","nativeMatchProof":"0123456789abcdef0123456789abcdef"},{"trackId":"42","title":"Second","album":"Album","albumId":"a1.alias.album.artist"},{"trackId":"42","title":"Duplicate"},{"trackId":"004","title":"Bad ID"}]})");
                    }
                }else if(i==40||i==41){
                    assert(req.path=="/api/v1/recordings/rec_0123456789abcdef0123456789abcdef?backendId=default");
                    answer(fd,i==40?R"({"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"default","title":"Aktueller Titel","durationKnown":false,"durationSeconds":3600,"metadata":{"state":"absent","source":"none","settled":false}})":
                        R"({"recordingId":"rec_0123456789abcdef0123456789abcdef","backendId":"default","title":"Aktueller Titel","durationKnown":true,"durationSeconds":3601,"metadata":{"state":"partial","source":"restfulapi-scraper-bridge","settled":true,"firstAired":"2005-01-02"}})");
                }else{
                    const std::string base="/api/v1/recordings/rec_0123456789abcdef0123456789abcdef/artwork";
                    const std::string backend=i>=25&&i<=28?"backend-b":"default";
                    const std::string scope="?backendId="+backend;
                    if(i==20||i==23||i==25||i==27||i==30){
                        assert(req.path==base+scope);
                        answer(fd,"{\"recordingId\":\"rec_0123456789abcdef0123456789abcdef\",\"backendId\":\""+backend+"\",\"items\":[{\"artworkId\":\"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\",\"kind\":\"poster\"}]}");
                    }else{
                        const bool preview=i==21||i==22||i==24||i==26||i==28||i==31;
                        assert(req.path==base+"/bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"+scope+(preview?"&variant=home":""));
                        if(i==21)answer(fd,R"({"code":"invalid_request"})","",400);
                        else if(i==28)answer(fd,R"({"code":"permission_denied"})","",403);
                        else answer(fd,"preview","",200,i==22||i==24?"private, max-age=300":"no-store");
                    }
                }
            }
            close(fd);
        }
        close(pairFd);
    });
    suiteosd::CoreAdminClient pairingClient("http://127.0.0.1:"+std::to_string(ntohs(bindTo.sin_port)));
    suiteosd::DevicePairing pairing;
    suiteosd::DeviceCredential credential;
    char vaultDir[]="/tmp/suiteosd-profile-XXXXXX";
    assert(mkdtemp(vaultDir));
    const auto vault=std::string(vaultDir)+"/devices.json";
    assert(pairingClient.beginPairing("OSD","test",pairing).ok&&pairing.userCode=="ABCD");
    assert(pairing.pollIntervalSeconds==3&&pairing.expiresAtEpoch>0);
    assert(!pairingClient.issuePairing(pairing,credential).ok);
    assert(pairingClient.completePairing(pairing,credential,vault).ok&&pairing.state=="pending");
    assert(pairing.pollIntervalSeconds==4&&credential.secret.empty());
    // Approved GET + one-shot POST, simulate local storage failure.
    assert(!pairingClient.completePairing(pairing,credential,vault+"/missing").ok);
    assert(pairing.token.empty()&&!credential.secret.empty());
    const auto issuedCopy=credential;
    // Retry storage only, then the authenticated GET. No second POST.
    assert(pairingClient.completePairing(pairing,credential,vault).ok&&credential.secret.empty());
    // Repeat status after completion and after reopening setup. Both must
    // authenticate with the existing credential, never issue a second POST.
    assert(pairing.requestId.empty()&&pairing.token.empty());
    const auto checked=pairingClient.completePairing(pairing,credential,vault);
    assert(checked.ok&&checked.message=="Erfolgreich gekoppelt");
    suiteosd::CoreAdminClient reopened(issuedCopy.origin);
    const auto restoredStatus=reopened.completePairing(pairing,credential,vault);
    assert(restoredStatus.ok&&restoredStatus.message=="Erfolgreich gekoppelt");
    assert(!reopened.completePairing(pairing,credential,vault+"/missing").ok);
    suiteosd::CoreGlobalSearch publicResults;
    assert(reopened.publicSearch("default","Will Smith",false,20,0,publicResults).ok);
    assert(publicResults.recordingTotal==11&&publicResults.recordings.size()==1&&publicResults.recordings[0].nativeId.empty());
    suiteosd::CoreSearchEvent detail;
    assert(reopened.publicRecordingDetail(publicResults.recordings[0],detail).ok&&detail.description=="Film");
    assert(detail.recordingMetadata.title=="Papillon"&&detail.recordingMetadata.release=="1973-12-16");
    assert(detail.recordingMetadata.runtime==151&&detail.recordingMetadata.genres.size()==1);
    assert(detail.recordingMetadata.gallery.size()==3);
    assert(detail.recordingMetadata.gallery[0].id=="bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");
    assert(detail.recordingMetadata.gallery[1].id=="cccccccccccccccccccccccccccccccc");
    assert(detail.recordingMetadata.gallery[2].id=="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    assert(detail.recordingMetadata.recordingDurationSeconds==9120&&detail.recordingMetadata.sizeMb==4096);
    assert(detail.recordingMetadata.collectionName=="Papillon-Reihe"&&detail.recordingMetadata.statusText=="Released");
    assert(detail.recordingMetadata.voteCount==123&&detail.recordingMetadata.absoluteEpisodeNumber==7);
    assert(detail.recordingMetadata.productionCountries==std::vector<std::string>{"Frankreich"});
    assert(detail.recordingMetadata.networks==std::vector<std::string>{"Arte"});
    assert(detail.recordingMetadata.settlementKnown&&detail.recordingMetadata.settled&&detail.recordingMetadata.state=="available");
    assert(detail.recordingMetadata.originalTitle=="Papillon original"&&detail.recordingMetadata.tagline=="Fixture tagline");
    assert(detail.recordingMetadata.people.size()==1&&detail.recordingMetadata.people.front().name=="Steve McQueen");
    assert(detail.posterArtworkId==std::string(32,'b')&&detail.fanartArtworkId==std::string(32,'c'));
    assert(detail.recordingMetadata.people.front().portraitArtworkId==std::string(32,'d'));
    assert(detail.recordingMetadata.people.front().portraitPath.empty());
    assert(reopened.publicSearch("default","Hobbit",true,20,20,publicResults).ok);
    assert(publicResults.epgTotal==21&&publicResults.epg[0].subtitle=="Hobbit");
    const auto denied=reopened.publicSearch("default","Ewan McGregor",false,20,0,publicResults);
    assert(!denied.ok&&denied.http==403&&denied.message=="permission_denied");
    assert(reopened.publicPeopleSearch("default","Will Smith",20,0,publicResults).ok);
    assert(publicResults.people.size()==1&&publicResults.people[0].name=="Will Smith");
    assert(publicResults.people[0].recordingCount==1&&publicResults.people[0].epgCount==1);
    assert(publicResults.recordingsReady&&publicResults.epgReady&&publicResults.recordingTotal==1&&publicResults.epgTotal==1);
    assert(publicResults.recordings[0].title=="I, Robot"&&publicResults.epg[0].title=="Film");
    assert(publicResults.recordings[0].artworkAvailable&&publicResults.epg[0].artworkAvailable);
    assert(publicResults.recordings[0].preferredArtworkId==std::string(32,'b'));
    assert(publicResults.people[0].portraitRecordingId=="rec_"+std::string(32,'2'));
    assert(publicResults.people[0].portraitArtworkId==std::string(32,'d'));
    const auto partial=reopened.publicPeopleSearch("default","Will Smith",20,0,publicResults);
    assert(partial.ok&&partial.message.find("permission_denied")!=std::string::npos);
    assert(publicResults.status=="partial"&&publicResults.people.size()==1&&publicResults.people[0].epgCount==0);
    assert(publicResults.recordingsReady&&!publicResults.epgReady);
    suiteosd::CoreSearchRecording imageRow;imageRow.id="rec_0123456789abcdef0123456789abcdef";imageRow.backendId="default";
    std::string imageBytes;
    std::string assetId;
    int maxAge=0;
    assert(reopened.publicRecordingArtwork(imageRow,imageBytes,&assetId,{},&maxAge).ok&&imageBytes==std::string("PNG\0test",8)&&maxAge==300);
    const auto scope=reopened.artworkCredentialScope();assert(!scope.empty());
    assert(scope==reopened.artworkCredentialScope());
    assert(assetId=="bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");
    const auto known=assetId;
    assert(reopened.publicRecordingArtwork(imageRow,imageBytes,&assetId,known).ok&&imageBytes.empty()&&assetId==known);
    assert(reopened.publicRecordingArtwork(imageRow,imageBytes).http==403&&imageBytes.empty());
    std::atomic<bool> stop{false},changed{false};
    suiteosd::RecordingProjectionFence recordingFence;
    reopened.recordingEvents("default",stop,changed,"recordings",&recordingFence);
    assert(changed.load()&&!recordingFence.capture());
    // A real invalid response must not trigger an automatic old-route read.
    assert(reopened.publicRecordingArtwork(imageRow,imageBytes,nullptr,{},&maxAge,{},true).http==400&&imageBytes.empty());
    assert(reopened.publicRecordingArtwork(imageRow,imageBytes,nullptr,{},&maxAge,{},true,std::string(32,'b')).ok&&imageBytes=="preview"&&maxAge==300);
    assert(reopened.publicRecordingArtwork(imageRow,imageBytes,nullptr,{},&maxAge,{},true).ok&&imageBytes=="preview"&&maxAge==300);
    imageRow.backendId="backend-b";
    assert(reopened.publicRecordingArtwork(imageRow,imageBytes,nullptr,{},&maxAge,{},true).ok&&imageBytes=="preview"&&maxAge==0);
    assert(reopened.publicRecordingArtwork(imageRow,imageBytes,nullptr,{},&maxAge,{},true).http==403&&imageBytes.empty());
    // SSE daemon epoch changes still notify the existing readback owner.
    // Preview uses the same documented route before and after reconnect.
    imageRow.backendId="default";changed.store(false);
    reopened.recordingEvents("default",stop,changed,"recordings",&recordingFence);
    assert(changed.load()&&!recordingFence.capture());
    assert(reopened.publicRecordingArtwork(imageRow,imageBytes,nullptr,{},&maxAge,{},true).ok&&imageBytes=="preview"&&maxAge==0);
    assert(!reopened.publicRecordingArtwork(imageRow,imageBytes,nullptr,{},nullptr,{},false,"https://ignored.invalid").ok);
    assert(reopened.publicRecordingArtwork(imageRow,imageBytes,nullptr,{},nullptr,"poster",false,detail.posterArtworkId).ok&&imageBytes=="direct poster");
    assert(reopened.publicRecordingArtwork(imageRow,imageBytes,nullptr,{},nullptr,"fanart",false,detail.fanartArtworkId).ok&&imageBytes=="direct fanart");
    suiteosd::CoreHomePage folders;
    assert(reopened.publicHomePage("default",suiteosd::HomeKind::Folders,"",6,0,2026,folders).ok);
    assert(folders.recordingScope.empty()); // Older Core: no cache proof.
    assert(folders.cards.size()==2&&folders.cards[0].recording.preferredArtworkId==std::string(32,'b'));
    assert(folders.cards[1].recording.preferredArtworkId.empty());
    auto updatedFolders=folders;
    updatedFolders.cards[0].recording.preferredArtworkId=std::string(32,'c');
    assert(!suiteosd::SameHomePage(folders,updatedFolders));
    suiteosd::CoreHomePage series;
    assert(reopened.publicSeriesPage("default",series,stop).ok);
    assert(series.recordingScope=="vsr-"+std::string(64,'a'));
    assert(series.cards.size()==2&&series.cards[0].title=="Serie A");
    const auto &group=series.cards.front();
    assert(group.kind==suiteosd::CoreHomeCard::Kind::Series&&group.count==3&&group.children.size()==2);
    assert(group.recording.preferredArtworkId=="sc1_"+std::string(32,'e'));
    assert(group.recording.id=="rec_"+std::string(32,'2'));
    assert(group.children[0].recording.preferredArtworkId==std::string(32,'b'));
    assert(group.children[0].children[0].recording.preferredArtworkId==std::string(32,'b'));
    assert(group.children[0].children[1].recording.preferredArtworkId.empty());
    assert(group.children[0].title=="Staffel 1"&&group.children[0].children[0].title=="Eins");
    assert(group.children[0].children[1].title=="Zwei");
    suiteosd::CoreSearchEvent seriesCompact;std::string seriesNative;
    assert(group.recording.nativeMatchProof.empty()&&group.children[0].recording.nativeMatchProof.empty());
    assert(reopened.resolveHomeRecording(group.children[0].children[1].recording,{"/video/a.rec"},seriesCompact,seriesNative).ok);
    assert(seriesNative=="/video/a.rec"&&seriesCompact.recordingMetadata.episodeNumber==2);
    auto changedProof=series;
    changedProof.cards[0].children[0].children[1].recording.nativeMatchProof.clear();
    assert(!suiteosd::SameHomePage(series,changedProof));
    assert(group.children[1].title=="Extras"&&group.children[1].children[0].subtitle=="Folge 1–2");
    assert(series.cards[1].children[0].title=="Staffel unbekannt");
    auto changedSeries=series;changedSeries.cards[0].children[0].children[0].title="Korrektur";
    assert(!suiteosd::SameHomePage(series,changedSeries));
    suiteosd::CoreHomePage facets,rootFolders;
    assert(reopened.publicHomeDirectory("default",suiteosd::HomeKind::Genres,facets,stop).ok);
    assert(facets.recordingScope=="vsr-"+std::string(64,'a'));
    assert(facets.cards.size()==2&&facets.cards[0].key=="drama"&&facets.cards[1].key=="action");
    assert(reopened.publicHomeDirectory("default",suiteosd::HomeKind::Folders,rootFolders,stop).ok);
    assert(rootFolders.recordingScope=="vsr-"+std::string(64,'a'));
    assert(rootFolders.cards.size()==2&&rootFolders.cards.front().kind==suiteosd::CoreHomeCard::Kind::Root);
    assert(rootFolders.cards.front().count==2&&rootFolders.cards.front().children[1].title=="B");
    assert(rootFolders.cards[1].key=="folder-a"&&!rootFolders.hasMore);
    const auto previousRoot=rootFolders;
    assert(!reopened.publicHomeDirectory("default",suiteosd::HomeKind::Folders,rootFolders,stop).ok);
    assert(suiteosd::SameHomePage(previousRoot,rootFolders));
    imageRow.title="Veralteter Kacheltitel";
    suiteosd::CoreSearchEvent pendingDetail;
    assert(reopened.publicRecordingDetail(imageRow,pendingDetail).ok);
    assert(pendingDetail.title=="Aktueller Titel"&&pendingDetail.recordingMetadata.runtime==0);
    assert(pendingDetail.recordingMetadata.recordingDurationSeconds==0&&pendingDetail.recordingMetadata.voteCount==0);
    assert(pendingDetail.recordingMetadata.collectionName.empty());
    assert(pendingDetail.recordingMetadata.settlementKnown&&!pendingDetail.recordingMetadata.settled);
    assert(reopened.publicRecordingDetail(imageRow,pendingDetail).ok);
    assert(pendingDetail.recordingMetadata.runtime==61&&pendingDetail.recordingMetadata.settled);
    assert(pendingDetail.recordingMetadata.firstAired=="2005-01-02");
    assert(reopened.publicRecordingArtwork(group.recording,imageBytes,nullptr,{},nullptr,{},true,group.recording.preferredArtworkId).ok&&imageBytes=="manual series cover");
    suiteosd::CoreRecordingGenre manualGenre;
    assert(reopened.publicRecordingGenre(imageRow,manualGenre).ok&&manualGenre.selectedGenreId.empty());
    assert(manualGenre.genres.size()==1&&manualGenre.genres.front().id=="drama");
    assert(reopened.setPublicRecordingGenre(imageRow,"drama",manualGenre).ok&&manualGenre.selectedGenreId=="drama");
    assert(reopened.setPublicRecordingGenre(imageRow,"",manualGenre).ok&&manualGenre.selectedGenreId.empty());
    const auto genreDenied=reopened.setPublicRecordingGenre(imageRow,"drama",manualGenre);
    assert(!genreDenied.ok&&genreDenied.http==403&&manualGenre.selectedGenreId.empty());
    suiteosd::CoreManualMetadata manual;
    suiteosd::CoreMetadataPage candidates,seasons,episodes;
    assert(reopened.publicManualMetadata(imageRow,manual).ok&&!manual.found&&manual.revision==0);
    assert(reopened.publicMetadataCandidates("default","Serie","series",candidates).ok&&candidates.candidates.size()==1);
    const auto &seriesCandidate=candidates.candidates.front();
    assert(reopened.publicMetadataSeriesLevel("default",seriesCandidate,nullptr,seasons).ok&&seasons.candidates.size()==1);
    assert(reopened.publicMetadataSeriesLevel("default",seriesCandidate,&seasons.candidates.front(),episodes).ok&&episodes.candidates.size()==1);
    assert(reopened.assignPublicMetadata(imageRow,episodes.candidates.front(),seriesCandidate.title,manual.revision).ok);
    assert(reopened.publicManualMetadata(imageRow,manual).ok&&manual.found&&manual.revision==1&&manual.candidate.externalId=="42");
    assert(reopened.withdrawPublicMetadata(imageRow,manual.revision).ok);
    assert(reopened.publicManualMetadata(imageRow,manual).ok&&!manual.found);
    suiteosd::CoreHomeCard hierarchyMember;
    assert(reopened.publicSeriesMember(imageRow,hierarchyMember,stop).ok&&hierarchyMember.hierarchy.revision==3);
    assert(hierarchyMember.nativeSeason==1&&hierarchyMember.nativeEpisode==2);
    suiteosd::CoreSeriesHierarchy desiredHierarchy,confirmed;
    desiredHierarchy.available=true;desiredHierarchy.groupType="season";desiredHierarchy.season=2;desiredHierarchy.episodeStart=3;
    assert(reopened.setPublicSeriesHierarchy(imageRow,desiredHierarchy,3,confirmed).ok&&confirmed.revision==4);
    desiredHierarchy.available=false;
    assert(reopened.setPublicSeriesHierarchy(imageRow,desiredHierarchy,4,confirmed).ok&&!confirmed.available);
    // Regression: a compact group without a cover must get a representative read.
    auto incomplete=series.cards[1];
    assert(incomplete.recording.preferredArtworkId.empty());
    assert(reopened.repairPublicSeriesCard(incomplete).ok);
    assert(incomplete.title=="The Knick"&&incomplete.nativeSeriesMetadata);
    assert(incomplete.key==series.cards[1].key&&incomplete.count==series.cards[1].count);
    assert(incomplete.recording.id=="rec_"+std::string(32,'4')&&incomplete.recording.preferredArtworkId==std::string(32,'f'));
    assert(incomplete.children.front().recording.preferredArtworkId==std::string(32,'f'));
    assert(reopened.repairPublicSeriesCard(incomplete).ok); // no duplicate request
    auto manualCoverRepair=series.cards[0];manualCoverRepair.nativeSeriesMetadata=false;
    assert(reopened.repairPublicSeriesCard(manualCoverRepair).ok&&manualCoverRepair.title=="Serie A korrigiert");
    assert(manualCoverRepair.recording.preferredArtworkId=="sc1_"+std::string(32,'e'));
    assert(manualCoverRepair.recording.id=="rec_"+std::string(32,'2'));
    auto deniedSeries=series.cards[1];
    assert(reopened.repairPublicSeriesCard(deniedSeries).http==403);
    assert(suiteosd::SameHomeCards({deniedSeries},{series.cards[1]}));
    suiteosd::CoreSearchEvent imageEvent;imageEvent.backendId="default";imageEvent.channelId="S19.2E-1-2-3";imageEvent.eventId="42";
    assert(reopened.publicEpgArtwork(imageEvent,imageBytes,true).ok&&imageBytes=="epg preview");
    assert(reopened.publicEpgArtwork(imageEvent,imageBytes,true).http==403&&imageBytes.empty());
    assert(reopened.publicEpgArtwork(imageEvent,imageBytes,true,true).ok&&imageBytes=="preferred epg preview");
    suiteosd::CoreHomePage moviePage;
    assert(reopened.publicHomePage("default",suiteosd::HomeKind::Movies,"",5,0,2026,moviePage).ok);
    // Raw members remain available to other owners; only the Home projection groups.
    assert(moviePage.recordingScope=="vsr-"+std::string(64,'a'));
    assert(moviePage.cards.size()==5&&moviePage.cards[0].kind==suiteosd::CoreHomeCard::Kind::Recording);
    assert(moviePage.cards[0].movieCollectionKey=="mc1_"+std::string(32,'a'));
    assert(moviePage.cards[3].title=="Einzelfilm"&&moviePage.cards[3].recording.canonicalTitle);
    assert(!moviePage.cards[4].recording.canonicalTitle);
    suiteosd::CoreSearchEvent compactDetail;std::string nativeMatch;
    assert(reopened.resolveHomeRecording(moviePage.cards[3].recording,{"/video/d.rec"},compactDetail,nativeMatch).ok);
    assert(nativeMatch=="/video/d.rec"&&compactDetail.recordingMetadata.title=="Einzelfilm");
    suiteosd::GroupMovieCollectionCards(moviePage);
    assert(moviePage.cards.size()==4&&moviePage.total==6&&moviePage.nextOffset==5&&moviePage.hasMore);
    const auto &filmGroup=moviePage.cards.front();
    assert(filmGroup.kind==suiteosd::CoreHomeCard::Kind::MovieCollection&&filmGroup.subtitle=="Filmreihe");
    assert(filmGroup.recording.id=="rec_"+std::string(32,'2'));
    assert(filmGroup.recording.preferredArtworkId==std::string(32,'b'));
    assert(moviePage.cards[1].kind==suiteosd::CoreHomeCard::Kind::MovieCollection);
    assert(moviePage.cards[1].title==filmGroup.title&&moviePage.cards[1].key!=filmGroup.key);
    assert(moviePage.cards[2].kind==suiteosd::CoreHomeCard::Kind::Recording&&moviePage.cards[3].kind==suiteosd::CoreHomeCard::Kind::Recording);
    const auto movieKey=filmGroup.movieCollectionKey+"/"+filmGroup.recording.id;
    suiteosd::CoreHomePage movieMembers;
    assert(reopened.publicHomePage("default",suiteosd::HomeKind::MovieCollection,movieKey,1,0,2026,movieMembers).ok);
    assert(movieMembers.recordingScope.empty()); // Backend mismatch.
    assert(movieMembers.total==2&&movieMembers.hasMore&&movieMembers.cards.front().kind==suiteosd::CoreHomeCard::Kind::Recording);
    assert(movieMembers.cards.front().title=="Teil eins"&&movieMembers.nextOffset==1);
    assert(reopened.resolveHomeRecording(movieMembers.cards.front().recording,{"/video/a.rec"},compactDetail,nativeMatch).ok&&nativeMatch=="/video/a.rec");
    assert(reopened.publicHomePage("default",suiteosd::HomeKind::MovieCollection,movieKey,1,1,2026,movieMembers).ok);
    assert(movieMembers.recordingScope.empty()); // Duplicate scope headers.
    assert(!movieMembers.hasMore&&movieMembers.cards.front().recording.id=="rec_"+std::string(32,'2'));
    movieMembers.recordingScope="vsr-"+std::string(64,'a');
    assert(reopened.publicHomePage("default",suiteosd::HomeKind::MovieCollection,movieKey,1,0,2026,movieMembers).http==403);
    assert(movieMembers.recordingScope.empty());
    using suiteosd::HomeKind;
    assert(suiteosd::IsPersonalHistory(HomeKind::Continue));
    assert(suiteosd::IsPersonalHistory(HomeKind::Recent));
    assert(!suiteosd::IsPersonalHistory(HomeKind::New));
    assert(!suiteosd::MayRetainHomeProjectionOnError(HomeKind::Continue,503));
    assert(!suiteosd::MayRetainHomeProjectionOnError(HomeKind::Recent,0));
    assert(suiteosd::MayRetainHomeProjectionOnError(HomeKind::New,503));
    assert(suiteosd::HomeReadStatusText({false,503,"backend_unavailable"})=="Core vorübergehend nicht verfügbar (HTTP 503)");
    assert(suiteosd::HomeReadStatusText({false,0,"Core-HTTP-Verbindung fehlgeschlagen"})=="Core-HTTP-Verbindung fehlgeschlagen");
    assert(suiteosd::HomeReadStatusText({false,403,"forbidden"})=="forbidden");
    assert(!suiteosd::MayRetainHomeProjectionOnError(HomeKind::New,403));
    using suiteosd::UseNativeHomeHistory;
    assert(UseNativeHomeHistory(HomeKind::Continue,false,"",0));
    assert(!UseNativeHomeHistory(HomeKind::Continue,true,"device",7));
    assert(UseNativeHomeHistory(HomeKind::Continue,true,"device",0));
    assert(!UseNativeHomeHistory(HomeKind::Continue,true,"account",0));
    assert(!UseNativeHomeHistory(HomeKind::Continue,true,"account",7));
    assert(!UseNativeHomeHistory(HomeKind::Recent,true,"account",7));
    assert(!UseNativeHomeHistory(HomeKind::Recent,true,"account",0));
    assert(!UseNativeHomeHistory(HomeKind::Recent,true,"device",1));
    assert(UseNativeHomeHistory(HomeKind::Recent,true,"device",0));
    assert(UseNativeHomeHistory(HomeKind::Continue,true,"",0));
    assert(!UseNativeHomeHistory(HomeKind::Continue,true,"",1));
    assert(UseNativeHomeHistory(HomeKind::Continue,true,"account",10,true));
    assert(!UseNativeHomeHistory(HomeKind::New,false,"",0));
    suiteosd::CoreHomePage localScope,sharedScope;
    localScope.historyScope="local";sharedScope.historyScope="account";
    assert(!suiteosd::SameHomePage(localScope,sharedScope));
    suiteosd::CoreRecordingProgress progress;
    assert(reopened.publicRecordingProgress(imageRow,progress).ok&&progress.revision==7&&
        progress.hasProgress&&progress.positionSeconds==120&&progress.durationSeconds==3600&&progress.playbackAccountRevision==3);
    const auto nativeBaseline=progress;
    assert(reopened.publicRecordingProgress(imageRow,progress).ok&&progress.revision==8&&
        !progress.hasProgress&&progress.positionSeconds==0&&progress.durationSeconds==-1&&progress.playbackAccountRevision==-1);
    assert(!reopened.publicRecordingProgress(imageRow,progress).ok&&progress.revision==-1);
    assert(!reopened.publicRecordingProgress(imageRow,progress).ok&&progress.revision==-1);
    assert(!reopened.publicRecordingProgress(imageRow,progress).ok&&progress.revision==-1&&progress.playbackAccountRevision==-1);
    assert(reopened.publicRecordingProgress(imageRow,progress).http==403&&progress.revision==-1);
    auto invalidProgressRow=imageRow;invalidProgressRow.id="rec_invalid";
    assert(!reopened.publicRecordingProgress(invalidProgressRow,progress).ok&&progress.revision==-1);
    auto oldBaseline=nativeBaseline;oldBaseline.playbackAccountRevision=-1;
    assert(!reopened.commitNativeRecordingProgress(imageRow,oldBaseline,{240,3600},"native-op").ok);
    assert(!reopened.commitNativeRecordingProgress(imageRow,nativeBaseline,{0,3600},"native-op").ok);
    assert(reopened.commitNativeRecordingProgress(imageRow,nativeBaseline,{240,3600},"native-op-1").ok);
    const auto conflict=reopened.commitNativeRecordingProgress(imageRow,nativeBaseline,{240,3600},"native-op-2");
    assert(!conflict.ok&&conflict.http==409);
    assert(std::string(conflict.nativeReplayDiagnosticCode())=="recording_progress_revision_conflict");
    const suiteosd::CoreStatus unknown{false,409,"private diagnostic\nsecret"};
    assert(std::string(unknown.nativeReplayDiagnosticCode())=="unclassified");
    for(const char *code:{"recording_native_evidence_unmatched","recording_native_identity_changed",
                          "recording_playback_account_revision_conflict"}){
        const suiteosd::CoreStatus known{false,409,code};
        assert(std::string(known.nativeReplayDiagnosticCode())==code);
    }
    assert(!reopened.commitNativeRecordingProgress(imageRow,nativeBaseline,{240,3600},"native-op-3").ok);
    assert(!reopened.commitNativeRecordingProgress(imageRow,nativeBaseline,{3600,3600},"native-not-attested").ok);
    assert(reopened.commitNativeRecordingProgress(imageRow,nativeBaseline,{3600,3600,true},"native-completed").ok);
    assert(!reopened.commitNativeRecordingProgress(imageRow,nativeBaseline,{3600,3600,true},"native-invalid-readback").ok);
    suiteosd::CoreHomePage musicHistory;
    assert(reopened.publicHomePage("default",HomeKind::MusicHistory,"",12,0,2026,musicHistory).ok);
    assert(musicHistory.cards.size()==3&&musicHistory.total==3&&!musicHistory.hasMore);
    assert(musicHistory.cards[0].kind==suiteosd::CoreHomeCard::Kind::MusicHistory&&musicHistory.cards[0].historyTrackId==9223372036854775806LL);
    assert(musicHistory.cards[1].historyAlbum&&musicHistory.cards[1].title=="Album"&&musicHistory.cards[2].title=="Second");
    assert(musicHistory.cards[0].music.id==0&&musicHistory.cards[0].recording.nativeId.empty());
    std::string musicProof,musicBytes;
    assert(reopened.publicMusicHistory("default",musicHistory,9223372036854775806LL,&musicProof).ok&&musicProof=="0123456789abcdef0123456789abcdef");
    assert(reopened.publicMusicArtwork("default",9223372036854775806LL,musicBytes).ok&&musicBytes=="music-cover");
    assert(!reopened.publicMusicHistory("default",musicHistory).ok&&musicHistory.cards.empty());
    assert(reopened.publicMusicHistory("default",musicHistory).http==403&&musicHistory.cards.empty());
    assert(!suiteosd::MayRetainHomeProjectionOnError(HomeKind::MusicHistory,503));
    suiteosd::CoreMetadataCandidate candidate;
    candidate.kind="movie";candidate.externalNamespace="movie";
    candidate.externalId="13";candidate.posterReference="/cover.jpg";
    assert(reopened.publicMovieCandidateArtwork("default",candidate,imageBytes,&maxAge).ok&&imageBytes=="candidate"&&maxAge==300);
    assert(reopened.publicMovieCandidateArtwork("default",candidate,imageBytes,&maxAge).ok&&imageBytes=="candidate"&&maxAge==0);
    assert(reopened.publicMovieCandidateArtwork("default",candidate,imageBytes,&maxAge).ok&&imageBytes=="candidate"&&maxAge==0);
    assert(reopened.publicMovieCandidateArtwork("default",candidate,imageBytes,&maxAge).http==403&&imageBytes.empty()&&maxAge==0);
    for(int i=0;i<3;++i){
        suiteosd::CoreHomePage combined;
        assert(reopened.publicHomeDirectory("default",HomeKind::Genres,combined,stop).ok);
        assert(combined.cards.size()==2);
        assert(combined.recordingScope==(i==0?"vsr-"+std::string(64,'a'):std::string{}));
    }
    // Three raw projection types, two same-title recordings each. The mock
    // accepts exactly one request per page and would fail an extra detail GET.
    const std::vector<std::string> names{"/video/a.rec","/video/b.rec","/video/d.rec"};
    for(auto kind:{HomeKind::New,HomeKind::Genre,HomeKind::Folders}){
        suiteosd::CoreHomePage compact;
        assert(reopened.publicHomePage("default",kind,kind==HomeKind::Genre?"action":"",6,0,2026,compact).ok);
        assert(compact.cards.size()==2);
        for(size_t i=0;i<compact.cards.size();++i){
            assert(reopened.resolveHomeRecording(compact.cards[i].recording,names,compactDetail,nativeMatch).ok);
            assert(nativeMatch==names[i]&&compactDetail.recordingMetadata.season==2&&compactDetail.recordingMetadata.episodeNumber==3);
            assert(compactDetail.posterArtworkId==std::string(32,'b'));
        }
    }
    suiteosd::CoreHomePage invalidProof;
    assert(reopened.publicHomePage("default",HomeKind::Genre,"action",6,0,2026,invalidProof).ok);
    assert(invalidProof.cards[0].recording.nativeMatchProof.empty()&&invalidProof.cards[1].recording.nativeMatchProof.empty());
    assert(reopened.resolveHomeRecording(invalidProof.cards[0].recording,names,compactDetail,nativeMatch).ok&&nativeMatch==names[0]);
    assert(reopened.resolveHomeRecording(invalidProof.cards[2].recording,names,compactDetail,nativeMatch).http==404&&nativeMatch.empty());
    assert(reopened.resolveHomeRecording(invalidProof.cards[0].recording,names,compactDetail,nativeMatch).http==403&&nativeMatch.empty());
    suiteosd::CoreHomePage oldCore;
    assert(reopened.publicHomePage("default",HomeKind::Genre,"action",6,0,2026,oldCore).ok);
    assert(oldCore.cards.front().recording.nativeMatchProof.empty());
    assert(reopened.publicHomePage("default",HomeKind::Genre,"action",6,0,2026,oldCore).ok);
    assert(reopened.setDeviceCredential(issuedCopy)); // new credential context resets negotiation
    assert(reopened.publicHomePage("default",HomeKind::Genre,"action",6,0,2026,oldCore).http==403);
    assert(reopened.publicHomePage("default",HomeKind::Genre,"action",6,0,2026,oldCore).http==401);
    pairMock.join();
    assert(suiteosd::loadDeviceProfile(vault,issuedCopy.origin,credential)&&credential.secret==issuedCopy.secret);
    pairingClient.setOrigin("https://other.invalid");
    assert(!pairingClient.setDeviceCredential(credential));
    assert(!pairingClient.testDevice().ok);
    suiteosd::DeviceCredential other{"https://other.invalid","device-b","cred-b","secret-b"};
    assert(suiteosd::saveDeviceProfile(vault,credential));
    assert(suiteosd::saveDeviceProfile(vault,other));
    struct stat vaultStat{};
    assert(stat(vault.c_str(),&vaultStat)==0&&(vaultStat.st_mode&0777)==0600);
    suiteosd::DeviceCredential restored;
    assert(suiteosd::loadDeviceProfile(vault,credential.origin,restored));
    assert(restored.secret==credential.secret&&restored.deviceId==credential.deviceId);
    assert(suiteosd::loadDeviceProfile(vault,other.origin,restored)&&restored.secret=="secret-b");
    assert(suiteosd::removeDeviceProfile(vault,credential.origin));
    assert(!suiteosd::loadDeviceProfile(vault,credential.origin,restored));
    assert(suiteosd::loadDeviceProfile(vault,other.origin,restored)&&restored.secret=="secret-b");
    unlink(vault.c_str());rmdir(vaultDir);

    {
        const int fd=socket(AF_INET,SOCK_STREAM,0);
        assert(fd>=0);
        sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        assert(bind(fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))==0);
        assert(listen(fd,2)==0);
        socklen_t len=sizeof(addr);
        assert(getsockname(fd,reinterpret_cast<sockaddr*>(&addr),&len)==0);
        const std::string origin="http://127.0.0.1:"+std::to_string(ntohs(addr.sin_port));
        std::thread mock([&]{
            for(int i=0;i<2;++i){
                const int conn=accept(fd,nullptr,nullptr);assert(conn>=0);
                const auto request=readRequest(conn);
                assert(request.method=="POST"&&request.path=="/api/v1/backends/default/metadata/resolve");
                assert((request.body.find("\"includeFacets\":1")!=std::string::npos)==(i==0));
                if(i==0)answer(conn,R"({"status":"matched","mediaType":"movie","movie":{"kind":"movie","providerId":"tmdb","externalNamespace":"movie","externalId":"13","title":"Film","genres":["Drama"],"collectionId":"42","collectionName":"Test Collection"}})");
                else answer(conn,R"({"status":"matched","mediaType":"movie","movie":{"kind":"movie","providerId":"tmdb","externalNamespace":"movie","externalId":"13","title":"Film"}})");
                close(conn);
            }
            close(fd);
        });
        suiteosd::CoreAdminClient client(origin);
        assert(client.setDeviceCredential({origin,"dev","cred","secret"}));
        suiteosd::CoreMovieResolution result;
        assert(client.publicResolveMovie("default","Film",0,result,false,true).ok);
        assert(result.movie.facetsAvailable&&result.movie.genres==std::vector<std::string>{"Drama"});
        assert(result.movie.collectionId=="42");
        assert(client.publicResolveMovie("default","Film",0,result).ok&&!result.movie.facetsAvailable);
        mock.join();
    }
    {
        const int fd=socket(AF_INET,SOCK_STREAM,0);assert(fd>=0);
        sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        assert(bind(fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))==0);
        assert(listen(fd,4)==0);
        socklen_t len=sizeof(addr);assert(getsockname(fd,reinterpret_cast<sockaddr*>(&addr),&len)==0);
        const std::string origin="http://127.0.0.1:"+std::to_string(ntohs(addr.sin_port));
        const std::string series=R"({"kind":"series","providerId":"tmdb","externalNamespace":"tv","externalId":"42","title":"Example","posterReference":"/series.jpg"})";
        const std::string episode=R"({"kind":"episode","providerId":"tmdb","externalNamespace":"tv-episode","externalId":"123","parentExternalId":"42","title":"Second","overview":"Synopsis","seasonNumber":1,"episodeNumber":2,"posterReference":"/still.jpg"})";
        const std::string season=R"({"kind":"season","providerId":"tmdb","externalNamespace":"tv-season","externalId":"77","parentExternalId":"42","title":"Staffel 1","seasonNumber":1,"posterReference":"/season.jpg"})";
        const auto matched=[&](std::string ep,std::string se){
            return std::string("{\"status\":\"matched\",\"mediaType\":\"episode\",\"series\":")+series+
                ",\"episode\":"+ep+(se.empty()?"":",\"season\":"+se)+"}";
        };
        std::thread mock([&]{
            for(int i=0;i<6;++i){
                const int conn=accept(fd,nullptr,nullptr);assert(conn>=0);
                const auto req=readRequest(conn);
                if(i==5){
                    assert(req.method=="GET"&&req.path.find("/api/v1/backends/default/metadata/artwork?externalNamespace=tv-season&externalId=77&posterReference=")==0);
                    answer(conn,"season-cover");
                }else{
                    assert(req.method=="POST"&&req.path=="/api/v1/backends/default/metadata/resolve");
                    assert(req.body.find("\"kind\":\"series\"")!=std::string::npos);
                    assert(req.body.find("\"seasonNumber\":1")!=std::string::npos&&req.body.find("\"episodeNumber\":2")!=std::string::npos);
                    assert(req.body.find("\"year\":2021")!=std::string::npos);
                    assert(req.body.find("\"episodeTitle\":\"Second\"")!=std::string::npos);
                    assert((req.body.find("\"includeSeason\":1")!=std::string::npos)==(i!=4));
                    if(i==0)answer(conn,matched(episode,season));
                    else if(i==1)answer(conn,matched(episode,"")); // older core
                    else if(i==2){auto wrong=episode;wrong.replace(wrong.find("parentExternalId\":\"42"),std::string("parentExternalId\":\"42").size(),"parentExternalId\":\"99");answer(conn,matched(wrong,season));}
                    else if(i==3){auto wrong=season;wrong.replace(wrong.find("seasonNumber\":1"),std::string("seasonNumber\":1").size(),"seasonNumber\":2");answer(conn,matched(episode,wrong));}
                    else answer(conn,R"({"status":"ambiguous"})");
                }
                close(conn);
            }
            close(fd);
        });
        suiteosd::CoreAdminClient client(origin);assert(client.setDeviceCredential({origin,"dev","cred","secret"}));
        suiteosd::CoreSeriesResolution result;
        const auto resolve=[&](bool wantSeason){return client.publicResolveEpisode("default","Example",1,2,2021,"Second",wantSeason,result);};
        assert(resolve(true).ok&&result.status=="matched"&&result.series.externalId=="42"&&result.episode.overview=="Synopsis"&&result.season.externalId=="77");
        const auto exactSeason=result.season;
        assert(resolve(true).ok&&result.episode.externalId=="123"&&result.season.externalId.empty());
        assert(!resolve(true).ok&&result.series.externalId.empty());
        assert(resolve(true).ok&&result.season.externalId.empty()&&result.status=="matched");
        assert(resolve(false).ok&&result.status=="ambiguous"&&result.episode.externalId.empty());
        std::string bytes;
        auto invalid=exactSeason;invalid.externalNamespace="movie";
        assert(!client.publicCandidateArtwork("default",invalid,bytes).ok);
        assert(!client.publicMovieCandidateArtwork("default",exactSeason,bytes).ok);
        assert(client.publicCandidateArtwork("default",exactSeason,bytes).ok&&bytes=="season-cover");
        mock.join();
    }
    suiteosd::CoreAdminClient operatorConfigured("http://192.0.2.1:18080");
    assert(operatorConfigured.configured());
    suiteosd::CoreAdminClient allowed("https://suite.example.invalid");
    assert(allowed.configured());
    return 0;
}
