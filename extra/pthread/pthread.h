// The part of pthread that SALOME KERNEL uses, implemented with the C++
// standard library. It is used with Visual C++, which has no pthread.h.
//
// Only what the trace collector of SALOMELocalTrace needs is here: mutexes,
// and threads that are created, exit and are joined once.
#ifndef SMESH_PTHREAD_H
#define SMESH_PTHREAD_H

#include <mutex>
#include <thread>

namespace smesh_pthread
{
  // A thread started with pthread_create. It is freed by pthread_join.
  struct Thread
  {
    std::thread thread;
  };

  // Thrown by pthread_exit to leave the thread function.
  struct Exit {};

  // The state of the calling thread, null if pthread_create did not start it.
  inline Thread*& current()
  {
    thread_local Thread* thread = nullptr;
    return thread;
  }
}

// A plain pointer, because SALOMELocalTrace copies thread IDs with memcpy.
typedef smesh_pthread::Thread* pthread_t;

typedef std::mutex pthread_mutex_t;

#define PTHREAD_MUTEX_INITIALIZER {}

inline int pthread_mutex_init(pthread_mutex_t*, const void*) { return 0; }
inline int pthread_mutex_destroy(pthread_mutex_t*) { return 0; }
inline int pthread_mutex_lock(pthread_mutex_t* mutex) { mutex->lock(); return 0; }
inline int pthread_mutex_unlock(pthread_mutex_t* mutex) { mutex->unlock(); return 0; }

inline int pthread_create(pthread_t* thread, const void*, void* (*start)(void*), void* argument)
{
  smesh_pthread::Thread* state = new smesh_pthread::Thread;
  *thread = state;
  state->thread = std::thread([state, start, argument]()
  {
    smesh_pthread::current() = state;
    try {
      start(argument);
    }
    catch (const smesh_pthread::Exit&) {
    }
  });
  return 0;
}

inline pthread_t pthread_self()
{
  return smesh_pthread::current();
}

// Wait for a thread started with pthread_create. A thread can be joined once.
//
// SALOME KERNEL joins its trace thread while the program exits. Windows has
// ended the thread by then, and joining a thread that was ended returns at
// once, where waiting for a signal from it would never return.
inline int pthread_join(pthread_t thread, void**)
{
  if (!thread)
    return 3; // ESRCH
  thread->thread.join();
  delete thread;
  return 0;
}

[[noreturn]] inline void pthread_exit(void*)
{
  throw smesh_pthread::Exit();
}

#endif
