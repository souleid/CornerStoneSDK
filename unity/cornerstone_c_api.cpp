// Copyright 2025 souleid
// C bridge over the Layer1 namespace API.

#include "cornerstone_c_api.h"

#include <mutex>
#include <new>
#include <unordered_set>

#include "src/cornerstonesdkcore.h"

namespace cs = cornerstone;

namespace {

// Per-request context handed to Layer1 as `user`. It lives until the
// completion trampoline runs, or until CSShutdown() frees what is left
// (Shutdown discards undelivered completions).
struct Request {
  CSProgressCallback on_progress;
  CSCompleteCallback on_complete;
  CSWorkFunction work;
  void* user;
};

std::mutex g_live_mu;
std::unordered_set<Request*> g_live;

Request* NewRequest(CSProgressCallback on_progress,
                    CSCompleteCallback on_complete, CSWorkFunction work,
                    void* user) {
  Request* r = new (std::nothrow) Request{ on_progress, on_complete, work,
                                           user };
  if (!r) return nullptr;
  try {
    std::lock_guard<std::mutex> lock(g_live_mu);
    g_live.insert(r);
  }
  catch (...) {
    delete r;
    return nullptr;
  }
  return r;
}

void FreeRequest(Request* r) {
  {
    std::lock_guard<std::mutex> lock(g_live_mu);
    g_live.erase(r);
  }
  delete r;
}

void FreeAllRequests() {
  std::lock_guard<std::mutex> lock(g_live_mu);
  for (Request* r : g_live) delete r;
  g_live.clear();
}

void ProgressTrampoline(cs::TaskId id, double progress, void* user) {
  Request* r = static_cast<Request*>(user);
  if (r->on_progress) r->on_progress(id, progress, r->user);
}

void CompleteTrampoline(cs::TaskId id, cs::Result result, void* user) {
  Request* r = static_cast<Request*>(user);
  const CSCompleteCallback callback = r->on_complete;
  void* const host_user = r->user;
  FreeRequest(r);
  if (callback) callback(id, static_cast<CSResult>(result), host_user);
}

// Runs on a worker. The context is freed only after the work returned.
cs::Result WorkTrampoline(void* user) {
  Request* r = static_cast<Request*>(user);
  return static_cast<cs::Result>(r->work(r->user));
}

}  // namespace

extern "C" {

  CS_API CSResult CS_CALL CSInitialize(uint32_t worker_count) {
    cs::InitParams params;
    params.worker_count = worker_count;
    return static_cast<CSResult>(cs::Initialize(params));
  }

  CS_API void CS_CALL CSShutdown(void) {
    cs::Shutdown();
    FreeAllRequests();
  }

  CS_API int32_t CS_CALL CSIsInitialized(void) {
    return cs::IsInitialized() ? 1 : 0;
  }

  CS_API CSResult CS_CALL CSRequestDownload(const char* url,
                                            const char* save_path,
                                            CSProgressCallback on_progress,
                                            CSCompleteCallback on_complete,
                                            void* user, uint64_t* out_id) {
    if (out_id) *out_id = cs::kInvalidTaskId;
    Request* r = NewRequest(on_progress, on_complete, nullptr, user);
    if (!r) return static_cast<CSResult>(cs::Result::kGenericError);

    cs::TaskId id = cs::kInvalidTaskId;
    const cs::Result result = cs::RequestDownload(
      url, save_path, on_progress ? &ProgressTrampoline : nullptr,
      &CompleteTrampoline, r, &id);
    if (result != cs::Result::kOk) {
      FreeRequest(r);
      return static_cast<CSResult>(result);
    }
    if (out_id) *out_id = id;
    return static_cast<CSResult>(cs::Result::kOk);
  }

  CS_API CSResult CS_CALL CSRequestWork(CSWorkFunction work,
                                        CSCompleteCallback on_complete,
                                        void* user, uint64_t* out_id) {
    if (out_id) *out_id = cs::kInvalidTaskId;
    if (!work) return static_cast<CSResult>(cs::Result::kInvalidArgument);
    Request* r = NewRequest(nullptr, on_complete, work, user);
    if (!r) return static_cast<CSResult>(cs::Result::kGenericError);

    cs::TaskId id = cs::kInvalidTaskId;
    const cs::Result result =
      cs::RequestWork(&WorkTrampoline, &CompleteTrampoline, r, &id);
    if (result != cs::Result::kOk) {
      FreeRequest(r);
      return static_cast<CSResult>(result);
    }
    if (out_id) *out_id = id;
    return static_cast<CSResult>(cs::Result::kOk);
  }

  CS_API CSResult CS_CALL CSCancel(uint64_t id) {
    return static_cast<CSResult>(cs::Cancel(id));
  }

  CS_API void CS_CALL CSCancelAll(void) {
    cs::CancelAll();
  }

  CS_API uint32_t CS_CALL CSRunCallbacks(void) {
    return static_cast<uint32_t>(cs::RunCallbacks());
  }

  CS_API const char* CS_CALL CSResultToString(CSResult result) {
    return cs::ResultToString(static_cast<cs::Result>(result));
  }

}  // extern "C"
