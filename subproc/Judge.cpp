//
// Created by Elmo on 12/1/26.
//

#include <semaphore.h>
#include <mqueue.h>

#include "../misc/NewDataTypes.h"
#include "../misc/Generators.h"

using namespace std;

namespace judge {
    static void run(const mqd_t judges_line, long *scoreboard_ptr, sem_t* sb_sem, const int NN_in_run) {

        NewDataTypes::Msg2Judge msg{};
        uint msg_priority;
        mq_receive(judges_line, reinterpret_cast<char *>(&msg),sizeof(msg),&msg_priority);

        Generators gen{};

        sem_wait(sb_sem);
        scoreboard_ptr[msg.NN1_id * NN_in_run + msg.NN2_id] = gen.get_rand_int(0, 100) ;
        sem_post(sb_sem);


        cout.flush();
        exit(0);
    }

}

