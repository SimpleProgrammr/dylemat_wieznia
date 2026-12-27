
#pragma once
#include <list>
#include <csignal>
#include <iomanip>
#include <iostream>
#include <map>
#include <utility>
#include <semaphore.h>
#include <unistd.h>
#include <mqueue.h>
#include <sys/mman.h>
#include <string>
#include <unordered_set>
#include <sys/stat.h>
class Intercoms {
    std::map<sem_t *, std::string> semaphores; // < address, name >
    std::map<void *, std::tuple<std::string,int, long>> shared_memory; // < address, < name , fd , size > >
    std::map<mqd_t, const char * > message_queues; // < address, name >
    std::unordered_set<const char *> pipes; // < name >


public:
    Intercoms() :semaphores(), message_queues() {};

    ~Intercoms() {
        close_all();
    };

    void close_all() {
        for (const auto& [ptr, name] : semaphores) {
            sem_close(ptr);
            sem_unlink(name.c_str());
        }

        for (const auto& [ptr, comb] : shared_memory) {
            auto [name, fd, size] = comb;
            munmap(ptr,size);
            close(fd);
            shm_unlink(name.c_str());
        }

        for (const auto [mq, name] : message_queues) {
            mq_close(mq);
            mq_unlink(name);
        }

        for (const auto path : pipes) {
            unlink(path);
        }
    }

    void doom() {
        semaphores.clear();
        shared_memory.clear();
        message_queues.clear();
        pipes.clear();
    }

    [[nodiscard]] sem_t* open_sem(const char * name, const unsigned int value, const int flags = O_CREAT, const mode_t perm = 0600) {


        auto sem = SEM_FAILED;

        do {
            if (flags & O_CREAT) {
                // value i perm sa czytane przez sem_open tylko przy O_CREAT
                sem = sem_open(name, flags, perm, value);
            } else {
                sem = sem_open(name, flags);
            }
        } while (sem == SEM_FAILED && errno == EINTR);  // ponow, gdy przerwal sygnal

        if (sem == SEM_FAILED) {
            const int err = errno;  // zapisz, zanim fprintf je nadpisze

            if (err == ENOENT) {
                std::fprintf(stderr, "open_sem('%s'): semafor nie istnieje (lub zla nazwa)\n", name);
            } else if (err == EACCES) {
                std::fprintf(stderr, "open_sem('%s'): brak uprawnien\n", name);
            } else if (err == EEXIST) {
                std::fprintf(stderr, "open_sem('%s'): semafor juz istnieje (O_EXCL)\n", name);
            } else {
                std::fprintf(stderr, "open_sem('%s'): errno=%d\n", name, err);
                perror("sem_open");
            }

            exit(errno);
        }

        semaphores.emplace(sem, name);
        errno = 0;
        return sem;
    }

    sem_t * get_sem(const char * name) const {
        for (const auto& semaphore : semaphores) {
            if (semaphore.second == name)
                return semaphore.first;
        }
        return nullptr;
    }

    void close_sem(sem_t *sem) {

        sem_close(sem);
        sem_unlink(semaphores[sem].c_str());

        semaphores.erase(sem);
    }

    static int timed_wait_sem(sem_t * sem, const long sec = 1) {
        errno = 0;

        timespec ts{};
        if ( clock_gettime(CLOCK_REALTIME, &ts) == -1)
            return -1;

        ts.tv_sec += sec;
        auto s = sem_timedwait(sem, &ts);

        while ( s == -1 && errno == EINTR)
            s = sem_timedwait(sem, &ts);

        return s;
    }



    [[nodiscard]] void* open_shm(const char *name, const unsigned long size , const int opening_flag = O_CREAT | O_RDWR, const int perm = 0600) {
        bool t = false;
        shm_opening:
            const auto shm = shm_open(name, opening_flag, perm);

        if (shm == -1) {
            int er = errno;
            if (!t && er == EEXIST && !(opening_flag & O_RDONLY)) {
                shm_unlink(name);
                t = true;
                goto shm_opening;
            }

            const std::string err = std::string("Unable to create shared memory ( name: ") + name  + " )";

            perror("shm_open");
            std::cerr << err << std::endl;
            exit(errno);
        }

        if (opening_flag & O_CREAT && ftruncate(shm, static_cast<off_t>( size )) == -1) {
            perror("ftruncate"); exit(errno);
        }

        int prot = (opening_flag & O_ACCMODE) == O_RDONLY ? PROT_READ : (PROT_READ | PROT_WRITE);
        auto shm_ptr = mmap(nullptr, size, prot, MAP_SHARED, shm, 0);

        if (shm_ptr == MAP_FAILED) {
            const std::string err = std::string("Unable to map shared memory ( name: ") + name  + " )";
            shm_unlink(name);
            close(shm);
            perror("mmap");
            std::cerr << err << std::endl;
            exit(errno);
        }


        std::tuple comb = {name,shm, size};
        shared_memory.emplace(shm_ptr,comb);

        return shm_ptr;
    }

    void close_shm( void * shm_ptr) {
        auto [name, fd, size] = shared_memory[shm_ptr];
        shared_memory.erase(shm_ptr);

        if (munmap(shm_ptr, size) == -1)
            perror("munmap");
        if (close(fd) == -1)
            perror("close");
        shm_unlink(name.c_str());

    }



    [[nodiscard]] mqd_t open_mq(const char * name, mq_attr &attributes, const int opening_flags = O_CREAT | O_RDWR, const int perm = 0600) {

        bool t =false;
        mq_opening:
            const auto mq = mq_open(name, opening_flags, perm, &attributes);
        if (mq == -1) {

            if (!t) {
                mq_unlink(name);
                t = true;
                goto mq_opening;
            }

            const std::string err = std::string("Unable to create message queue ( name: ") + name  + " )";

            perror("mq_open");
            std::cerr << err << std::endl;
            exit(1);
        }

        message_queues.emplace(mq, name);

        return mq;
    }

    void close_mq (const mqd_t mq) {
        const auto name = message_queues[mq];
        mq_close(mq);
        mq_unlink(name);

        message_queues.erase(mq);

    }

    void mkpipe(const char * path, const int perm = 0600) {
        //std::cerr << "-------------------------" << path << std::endl;
        if (mkfifo(path ,perm) == -1) {
            perror("mkfifo");
            //std::cerr << name << std::endl;
            exit(errno);
        }
        pipes.emplace(path);
    }
    void close_pipe(const char * path) {
        //std::cerr << "Close pipe " << path << std::endl;
        if (pipes.contains(path)) {
            unlink(path);
            pipes.erase(path);
        }
        else {
            std::cerr << "Requested closure on unknown pipe";
        }
    }
};
