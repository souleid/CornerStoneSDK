// Copyright 2025 souleid
//
// C ABI over the Layer1 API, for hosts that cannot call C++ directly
// (Unity P/Invoke). Same contracts as src/cornerstonesdkcore.h:
// callbacks run only inside CSRunCallbacks(), strings are UTF-8 and copied
// before the call returns, and every accepted request completes exactly once
// unless CSShutdown() comes first.

#ifndef UNITY_CORNERSTONE_C_API_H_
#define UNITY_CORNERSTONE_C_API_H_

#include <stdint.h>

#if defined(_WIN32)
#define CS_API __declspec(dllexport)
#define CS_CALL __cdecl
#else
#define CS_API __attribute__((visibility("default")))
#define CS_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif
  // Same values as cornerstone::Result.
  typedef int32_t CSResult;

  typedef void (CS_CALL* CSProgressCallback)(uint64_t id, double progress,
                                             void* user);
  typedef void (CS_CALL* CSCompleteCallback)(uint64_t id, CSResult result,
                                             void* user);
  // Runs on an SDK worker thread.
  typedef CSResult (CS_CALL* CSWorkFunction)(void* user);

  CS_API CSResult CS_CALL CSInitialize(uint32_t worker_count);
  CS_API void CS_CALL CSShutdown(void);
  CS_API int32_t CS_CALL CSIsInitialized(void);

  CS_API CSResult CS_CALL CSRequestDownload(const char* url,
                                            const char* save_path,
                                            CSProgressCallback on_progress,
                                            CSCompleteCallback on_complete,
                                            void* user, uint64_t* out_id);

  CS_API CSResult CS_CALL CSRequestWork(CSWorkFunction work,
                                        CSCompleteCallback on_complete,
                                        void* user, uint64_t* out_id);

  CS_API CSResult CS_CALL CSCancel(uint64_t id);
  CS_API void CS_CALL CSCancelAll(void);

  // Returns how many callbacks ran.
  CS_API uint32_t CS_CALL CSRunCallbacks(void);

  CS_API const char* CS_CALL CSResultToString(CSResult result);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // UNITY_CORNERSTONE_C_API_H_
