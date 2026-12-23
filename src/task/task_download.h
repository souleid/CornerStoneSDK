// Copyright 2025 souleid
#ifndef SRC_TASK_TASK_DOWNLOAD_H_
#define SRC_TASK_TASK_DOWNLOAD_H_

#include <curl/curl.h>

#include <cstddef>

#include "src/memory/memoryutils.h"
#include "src/task/task.h"

namespace cornerstone {

class TaskDownload : public Task {
 public:
  // Called on the worker thread with progress in [0, 1].
  using ProgressSink = void (*)(TaskId id, double progress);

  // All strings are UTF-8 and copied here. ca_bundle may be null or empty.
  TaskDownload(TaskId task_id,
     const char* url,
     const char* save_path,
     const char* ca_bundle,
     ProgressSink progress_sink);
  ~TaskDownload() override = default;

  Result Run() override;

  // curl_global_init / curl_global_cleanup are reference counted by libcurl,
  // so pairing them with Initialize / Shutdown is safe even when the engine
  // uses libcurl too.
  static bool GlobalInit();
  static void GlobalCleanup();

 private:
  static std::size_t WriteCallback(void* ptr, std::size_t size,
    std::size_t nmemb, void* stream);

  static int XferinfoCallback(void* clientp, curl_off_t dltotal,
    curl_off_t dlnow, curl_off_t ultotal,
    curl_off_t ulnow);

  String url_;
  String save_path_;
  String ca_bundle_;
  ProgressSink progress_sink_;
};

}  // namespace cornerstone

#endif  // SRC_TASK_TASK_DOWNLOAD_H_
