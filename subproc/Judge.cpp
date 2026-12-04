//
// Created by pelon.michal.158208 on 12/1/26.
//

#include <cstdlib>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <mqueue.h>

#include "../misc/NewDataTypes.h"

namespace judge {
    static void run(const mqd_t msq_id, const long int receiver_id, void *shm_ptr) {
        NewDataTypes::Msg2Judge msg;

        uint priority;

        if (mq_receive(msq_id, reinterpret_cast<char *>(&msg), sizeof(NewDataTypes::Msg2Judge), &priority) ==-1) {
            std::cerr << "Unable to receive message";
            perror("mq_receive");
            exit(1);
        }

        std::cout <<"Message:\n"<< msg.to_string();



        exit(0);
    }

}

