// POSIX semaphores as SALOME KERNEL uses them, implemented with the C++
// standard library. See pthread.h in this directory.
#ifndef SMESH_SEMAPHORE_H
#define SMESH_SEMAPHORE_H

#include <condition_variable>
#include <mutex>

struct sem_t
{
  std::mutex mutex;
  std::condition_variable changed;
  int count = 0;
};

inline int sem_init(sem_t* semaphore, int, unsigned int value)
{
  std::lock_guard<std::mutex> lock(semaphore->mutex);
  semaphore->count = static_cast<int>(value);
  return 0;
}

inline int sem_destroy(sem_t*) { return 0; }

inline int sem_wait(sem_t* semaphore)
{
  std::unique_lock<std::mutex> lock(semaphore->mutex);
  semaphore->changed.wait(lock, [semaphore]() { return semaphore->count > 0; });
  --semaphore->count;
  return 0;
}

inline int sem_post(sem_t* semaphore)
{
  {
    std::lock_guard<std::mutex> lock(semaphore->mutex);
    ++semaphore->count;
  }
  semaphore->changed.notify_one();
  return 0;
}

inline int sem_getvalue(sem_t* semaphore, int* value)
{
  std::lock_guard<std::mutex> lock(semaphore->mutex);
  *value = semaphore->count;
  return 0;
}

#endif
