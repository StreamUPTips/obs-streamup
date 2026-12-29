#include "http-client.hpp"
#include <streamup/debug-logger.hpp>
#include "../version.h"
#include <curl/curl.h>
#include <pthread.h>
#include <atomic>
#include <obs-module.h>

namespace StreamUP {  
namespace HttpClient {

static std::atomic<bool> g_cancelled{false};

void CancelAll()
{
    g_cancelled = true;
}

bool IsCancelled()
{
    return g_cancelled;
}

// curl calls this about once a second even while nothing arrives. Returning
// non-zero ends the request.
static int ProgressCallback(void* handle, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
    if (!g_cancelled)
        return 0;
#if LIBCURL_VERSION_NUM >= 0x075700
    // Without this curl waits for a stuck DNS lookup before it returns.
    curl_easy_setopt(static_cast<CURL*>(handle), CURLOPT_QUICK_EXIT, 1L);
#else
    (void)handle;
#endif
    return 1;
}

size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* out)
{
    size_t totalSize = size * nmemb;
    out->append((char*)contents, totalSize);
    return totalSize;
}

bool MakeGetRequest(const std::string& url, std::string& response)
{
    if (g_cancelled)
        return false;

    CURL* curl = curl_easy_init();
    if (!curl) {
        StreamUP::DebugLogger::LogError("HttpClient", "Failed to initialize curl");
        return false;
    }

    // Set headers for GitHub API compatibility
    struct curl_slist* headers = nullptr;
    std::string userAgent = std::string("User-Agent: StreamUP-OBS-Plugin/") + PROJECT_VERSION;
    headers = curl_slist_append(headers, userAgent.c_str());
    headers = curl_slist_append(headers, "Accept: application/vnd.github.v3+json");
    
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, ProgressCallback);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, curl);
    
    CURLcode res = curl_easy_perform(curl);
    
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        StreamUP::DebugLogger::LogWarningFormat("HttpClient", "HTTP request failed: %s", curl_easy_strerror(res));
        return false;
    }

    return true;
}

struct AsyncRequestData {
    std::string url;
    std::function<void(const std::string&, const std::string&, bool)> callback;
};

void* AsyncRequestThread(void* arg)
{
    AsyncRequestData* asyncData = (AsyncRequestData*)arg;
    std::string response;
    
    bool success = MakeGetRequest(asyncData->url, response);
    
    // Call the callback with the results
    if (!g_cancelled)
        asyncData->callback(asyncData->url, response, success);
    
    // Clean up
    delete asyncData;
    return nullptr;
}

bool MakeAsyncGetRequest(const std::string& url, 
                        std::function<void(const std::string&, const std::string&, bool)> callback)
{
    AsyncRequestData* asyncData = new AsyncRequestData{url, callback};
    
    pthread_t thread;
    int result = pthread_create(&thread, nullptr, AsyncRequestThread, asyncData);
    
    if (result != 0) {
        StreamUP::DebugLogger::LogError("HttpClient", "Failed to create HTTP request thread");
        delete asyncData;
        return false;
    }
    
    // Detach thread so it cleans up automatically
    pthread_detach(thread);
    return true;
}

} // namespace HttpClient
} // namespace StreamUP
