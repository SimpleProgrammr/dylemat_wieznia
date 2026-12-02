//
// Created by pelon.michal.158208 on 12/1/26.
//

#include <cstdlib>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <mqueue.h>

#include "../misc/NewDataTypes.h"

namespace judge {
    static void run(mqd_t msq_id, const long int receiver_id, void *shm_ptr = nullptr) {
        NewDataTypes::Msg2Judge msg;
        uint priority;
        mq_attr real{};
        mq_getattr(msq_id, &real);
        std::cout << "queue msgsize = " << real.mq_msgsize
                  << ", sizeof(msg) = " << sizeof(msg) << std::endl;

        if (mq_receive(msq_id, reinterpret_cast<char *>(&msg), sizeof(NewDataTypes::Msg2Judge), &priority) ==-1) {
            perror("mq_receive");
            exit(1);
        }

        std::cout <<"Message:\n"<< msg.to_string();



        exit(0);
    }

}

