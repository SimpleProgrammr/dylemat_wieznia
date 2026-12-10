//
// Created by Elmo on 24/11/2026.
//

#pragma once
#include <list>
#include <csignal>
#include <iostream>
#include <map>
#include <utility>
#include <semaphore.h>
#include <unistd.h>
#include <mqueue.h>
#include <sys/mman.h>
#include <string>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

class Intercoms {

    std::map<sem_t *, const char*> semaphores; // < address, name >
    std::map<void *, std::tuple<const char*,int, long>> shared_memory; // < address, < name , fd , size > >
    std::map<mqd_t, const char * > message_queues; // < address, name >
    std::vector<std::pair<int,int>> pipes; // < <read fd, write fd> >


    public:
    Intercoms() :semaphores(), message_queues() {};

    ~Intercoms() {
        for (auto [ptr, name] : semaphores) {
            sem_close(ptr);
            sem_unlink(name);
        }

        for (auto [ptr, comb] : shared_memory) {
            auto [name, fd, size] = comb;
            munmap(ptr,size);
            close(fd);
            shm_unlink(name);
        }

        for (auto [mq, name] : message_queues) {
            mq_close(mq);
            mq_unlink(name);
        }

        for ( auto [rd, wr]: pipes) {
            close(rd);
            close(wr);
        }
    };



    sem_t *open_sem(const char *name, const int value = 0, const int opening_flag = O_CREAT | O_RDWR, const int perm = 600) {
        bool t = false;
    sem_opening:
        sem_t *sem = sem_open(name, opening_flag, perm, value);

        if (sem == nullptr){

            if (!t) {
                sem_unlink(name);
                t = true;
                goto sem_opening;
            }

            const std::string err = std::string("Unable to create semaphore ( name: ") + name  + " )";
            perror("sem_open");
            exit(1);
        }

        semaphores.emplace(sem, name);
        return sem;
    }

    void close_sem(sem_t *sem) {

        sem_close(sem);
        sem_unlink(semaphores[sem]);

        semaphores.erase(sem);
    }



    void* open_shm(const char *name, const unsigned long size , const int opening_flag = O_CREAT | O_RDWR, const int perm = 600) {
        bool t = false;
    shm_opening:
        const auto shm = shm_open(name, opening_flag, perm);

        if (shm == -1) {

            if (!t) {
                shm_unlink(name);
                t = true;
                goto shm_opening;
            }

            const std::string err = std::string("Unable to create shared memory ( name: ") + name  + " )";

            perror("shm");
            std::cerr << err << std::endl;
            exit(errno);
        }

        if (ftruncate(shm, static_cast<__off_t>(size)) == -1) {
            perror("ftruncate");
            exit(1);
        };

        auto shm_ptr = mmap(nullptr, size,PROT_READ | PROT_WRITE, MAP_SHARED, shm, 0);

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

        munmap(shm_ptr,size);
        close(fd);
        shm_unlink(name);

    }



    mqd_t open_mq(const char * name, mq_attr &attributes, const int opening_flags = O_CREAT | O_RDWR, const int perm = 0600) {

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


    std::pair<int,int> open_pipe(const int perm = 0600) {
        int pipe_fd[2];
        if (pipe(pipe_fd) == -1) {
            std::cerr << "Unable to open pipe\n";
            perror("pipe");
            exit(errno);
        }
        pipes.emplace_back(pipe_fd[0], pipe_fd[1]);
        return {pipe_fd[0], pipe_fd[1]};
    }
};
