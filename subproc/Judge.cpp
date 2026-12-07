//
// Created by pelon.michal.158208 on 12/1/26.
//

#include <cstdlib>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <semaphore.h>
#include <mqueue.h>

#include "../misc/NewDataTypes.h"

using namespace std;

namespace judge {
    static void run(const mqd_t judges_line, long *scoreboard_ptr, sem_t* sb_sem, const int NN_in_run) {

        NewDataTypes::Msg2Judge msg{};
        uint msg_priority;
        mq_receive(judges_line, reinterpret_cast<char *>(&msg),sizeof(msg),&msg_priority);


        sem_wait(sb_sem);
        scoreboard_ptr[msg.NN1_id * NN_in_run + msg.NN2_id] += 100;
        sem_post(sb_sem);


        cout.flush();
        exit(0);
    }

}

