// Copyright 2025 souleid
#include "src/task/task_download.h"

#include <cstdio>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace cornerstone {
namespace {

constexpr long kConnectTimeoutSec = 15;   // NOLINT
constexpr long kStallTimeoutSec = 30;     // NOLINT

#if defined(_WIN32)
// Paths arrive as UTF-8. The narrow CRT functions would read them in the
// ANSI code page and break non-ASCII (e.g. Korean) paths, so go wide.
std::vector<wchar_t> Utf8ToWide(const char* utf8) {
  const int len = ::MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
  if (len <= 0) return {};
  std::vector<wchar_t> wide(static_cast<std::size_t>(len));
  ::MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wide.data(), len);
  return wide;
}
#endif

std::FILE* OpenForWrite(const char* path) {
#if defined(_WIN32)
  const std::vector<wchar_t> wide = Utf8ToWide(path);
  if (wide.empty()) return nullptr;
  std::FILE* file = nullptr;
  if (::_wfopen_s(&file, wide.data(), L"wb") != 0) return nullptr;
  return file;
#else
  return std::fopen(path, "wb");
#endif
}

void RemoveFile(const char* path) {
#if defined(_WIN32)
  const std::vector<wchar_t> wide = Utf8ToWide(path);
  if (!wide.empty()) ::_wremove(wide.data());
#else
  std::remove(path);
#endif
}

struct CallbackState {
  std::FILE* file;
  TaskDownload* task;
  TaskDownload::ProgressSink sink;
  bool write_failed;
};

}  // namespace

TaskDownload::TaskDownload(TaskId task_id,
  const char* url,
  const char* save_path,
  const char* ca_bundle,
  ProgressSink progress_sink)
  : Task(task_id),
  url_(url ? url : ""),
  save_path_(save_path ? save_path : ""),
  ca_bundle_(ca_bundle ? ca_bundle : ""),
  progress_sink_(progress_sink) {
}

bool TaskDownload::GlobalInit() {
  return curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
}

void TaskDownload::GlobalCleanup() {
  curl_global_cleanup();
}

std::size_t TaskDownload::WriteCallback(void* ptr, std::size_t size,
  std::size_t nmemb, void* stream) {
  CallbackState* state = static_cast<CallbackState*>(stream);
  const std::size_t total_size = size * nmemb;
  const std::size_t written = std::fwrite(ptr, 1, total_size, state->file);
  if (written != total_size) state->write_failed = true;
  return written;
}

int TaskDownload::XferinfoCallback(void* clientp, curl_off_t dltotal,
  curl_off_t dlnow, curl_off_t /*ultotal*/,
  curl_off_t /*ulnow*/) {
  CallbackState* state = static_cast<CallbackState*>(clientp);
  TaskDownload* task = state->task;

  // Non-zero aborts the transfer with CURLE_ABORTED_BY_CALLBACK.
  if (task->IsCancelled()) {
    return 1;
  }

  if (state->sink && dltotal > 0 && dlnow <= dltotal) {
    state->sink(task->GetTaskId(),
      static_cast<double>(dlnow) / static_cast<double>(dltotal));
  }
  return 0;
}

Result TaskDownload::Run() {
  if (IsCancelled()) return Result::kCancelled;
  if (url_.empty() || save_path_.empty()) return Result::kInvalidArgument;

  std::FILE* file = OpenForWrite(save_path_.c_str());
  if (!file) return Result::kFileError;

  CURL* curl = curl_easy_init();
  if (!curl) {
    std::fclose(file);
    RemoveFile(save_path_.c_str());
    return Result::kGenericError;
  }

  CallbackState state = { file, this, progress_sink_, false };

  curl_easy_setopt(curl, CURLOPT_URL, url_.c_str());
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &state);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  // Without this a 404 page would be saved as a successful download.
  curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, kConnectTimeoutSec);
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, kStallTimeoutSec);

  curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, XferinfoCallback);
  curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &state);

  curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
  curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
  if (!ca_bundle_.empty()) {
    curl_easy_setopt(curl, CURLOPT_CAINFO, ca_bundle_.c_str());
  } else {
#if defined(_WIN32)
    // OpenSSL has no CA store of its own on Windows; trust the OS store.
    curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS,
                     static_cast<long>(CURLSSLOPT_NATIVE_CA));  // NOLINT
#endif
  }

  const CURLcode res = curl_easy_perform(curl);
  curl_easy_cleanup(curl);
  const bool closed = std::fclose(file) == 0;

  Result result = Result::kOk;
  if (res == CURLE_OK && closed) {
    result = Result::kOk;
  } else if (IsCancelled() || res == CURLE_ABORTED_BY_CALLBACK) {
    result = Result::kCancelled;
  } else if (state.write_failed || res == CURLE_WRITE_ERROR || !closed) {
    result = Result::kFileError;
  } else {
    result = Result::kNetworkError;
  }

  if (result == Result::kOk) {
    if (progress_sink_) progress_sink_(GetTaskId(), 1.0);
  } else {
    // Never leave a half-written file that looks like a finished download.
    RemoveFile(save_path_.c_str());
  }
  return result;
}

}  // namespace cornerstone
