
#pragma once

#include <complex>
#include <signal.h>
#include <semaphore.h>

#include "../misc/NewDataTypes.h"
#include "../misc/NewDataTypes.h"

namespace prisoner {
    static void run(const NewDataTypes::PrisonerBundle &pb) {
        //SignalSetup( SIGTERM, sigterm_handler );

        int game_sem_val = 0;
        while (sem_getvalue(pb.game_sem, &game_sem_val) != -1 && game_sem_val != 0) {

            sem_wait(pb.in_use_sem);
            //TODO: Math

            pb.board[0]=0;
            pb.board[1]=0;
            sem_post(pb.in_use_sem);
            /*
            // Shifting input nodes values
            //for (unsigned long i = NN.input_nodes.size()-1; i > 0; i--) {
            //    NN.input_nodes[i+1] = NN.input_nodes[i];
            //}

            char c = '\0';
            read(in_pipe, &c, sizeof(char));
            if (c == '\0') {
                close(in_pipe);
                close(out_pipe);
                std::cerr << "Broken pipe: " <<getpid()<<"\n";
                break;
            }
            std::cout << "KID " << getpid() << " RCV: "<< c << std::endl;

            // Calculating hidden nodes
            for (int i = 0; i < NN.hidden_nodes_count; i++) {
                NN.hidden_nodes[i] =0;
                int in = 0;
                for (const auto w : NN.in2hidden_weights[i]) {
                    NN.hidden_nodes[i] += w * NN.input_nodes[in];
                    in++;
                }
            }


            // Calculating output
            double out_val = 0;
            int in = 0;
            for (const auto w : NN.hidden2out_weights[0]) {
                out_val += NN.hidden_nodes[in] * w;
                in++;
            }

            NN.output = (std::tanh(out_val) > 0);

            // Sending response

            NN.output = false;
            std::cout << "KID " << getpid() << " SEND" << std::endl;
            write(out_pipe,&NN.output,sizeof(bool));
        }



        close(in_pipe);
        close(out_pipe);
        */
            return;
        }
    }
}
