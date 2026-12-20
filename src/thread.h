#ifndef NDB_THREAD_H
#define NDB_THREAD_H

#ifdef _WIN32
  #include <windows.h>

  #define     ErrCode()       GetLastError()
// Define POSIX-like thread types
typedef HANDLE pthread_t;
typedef CRITICAL_SECTION pthread_mutex_t;
typedef CONDITION_VARIABLE pthread_cond_t;

#define ErrCode() GetLastError()

// Mutex functions
#define pthread_mutex_init(mutex, attr) \
    (InitializeCriticalSection(mutex), 0)

#define pthread_mutex_destroy(mutex) \
    (DeleteCriticalSection(mutex), 0)

#define pthread_mutex_lock(mutex) \
    (EnterCriticalSection(mutex), 0)

#define pthread_mutex_unlock(mutex) \
    (LeaveCriticalSection(mutex), 0)

// Condition variable functions
#define pthread_cond_init(cond, attr) \
    (InitializeConditionVariable(cond), 0)

#define pthread_cond_destroy(cond)

#define pthread_cond_signal(cond) \
    (WakeConditionVariable(cond), 0)

#define pthread_cond_broadcast(cond) \
    (WakeAllConditionVariable(cond), 0)

#define pthread_cond_wait(cond, mutex) \
    (SleepConditionVariableCS(cond, mutex, INFINITE) ? 0 : ErrCode())

// grain fork: a bounded wait, and a monotonic clock in milliseconds
#define ndb_cond_timedwait_ms(cond, mutex, ms) \
    (SleepConditionVariableCS(cond, mutex, (DWORD)(ms)) ? 0 : ErrCode())

static inline uint64_t ndb_now_ms(void)
{
	return (uint64_t)GetTickCount64();
}

#define pthread_cond_broadcast(cond) \
    (WakeAllConditionVariable(cond), 0)

// Thread functions
#define THREAD_CREATE(thr, start, arg) \
    (((thr = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)start, arg, 0, NULL)) != NULL) ? 0 : ErrCode())

#define THREAD_FINISH(thr) \
    (WaitForSingleObject(thr, INFINITE), CloseHandle(thr), 0)

#define THREAD_TERMINATE(thr) \
    (TerminateThread(thr, 0) ? ErrCode() : 0)

#else // _WIN32
  #include <pthread.h>

  //#define     ErrCode()       errno

  // grain fork: ask for an explicit stack. musl gives new threads 128 KiB,
  // and the writer thread's batch arrays alone take ~290 KiB of its frame,
  // so on Alpine it overflowed into whatever sat below it. 8 MiB is what
  // glibc hands out by default, so every libc now behaves the same.
  #define NDB_THREAD_STACK_SIZE (8 * 1024 * 1024)

  static inline int ndb_thread_create(pthread_t *thr,
				      void *(*start)(void *), void *arg)
  {
	pthread_attr_t attr;
	int rc;

	if ((rc = pthread_attr_init(&attr)))
		return rc;
	if ((rc = pthread_attr_setstacksize(&attr, NDB_THREAD_STACK_SIZE)) == 0)
		rc = pthread_create(thr, &attr, start, arg);
	pthread_attr_destroy(&attr);
	return rc;
  }

  // grain fork: a bounded wait, and a monotonic clock in milliseconds
  #include <time.h>
  #include <stdint.h>

  static inline int ndb_cond_timedwait_ms(pthread_cond_t *cond,
					  pthread_mutex_t *mutex, int ms)
  {
	struct timespec ts;

	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_sec += ms / 1000;
	ts.tv_nsec += (long)(ms % 1000) * 1000000L;
	if (ts.tv_nsec >= 1000000000L) {
		ts.tv_sec++;
		ts.tv_nsec -= 1000000000L;
	}
	return pthread_cond_timedwait(cond, mutex, &ts);
  }

  static inline uint64_t ndb_now_ms(void)
  {
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
  }

  #define THREAD_CREATE(thr,start,arg)	ndb_thread_create(&(thr),start,arg)
  #define THREAD_FINISH(thr)	pthread_join(thr,NULL)
  #define THREAD_TERMINATE(thr)	pthread_exit(&thr)
  
  #define LOCK_MUTEX(mutex)	pthread_mutex_lock(mutex)
  #define UNLOCK_MUTEX(mutex)	pthread_mutex_unlock(mutex)

#endif

#endif // NDB_THREAD_H
