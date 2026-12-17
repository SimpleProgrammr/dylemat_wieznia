
#pragma once

#include <complex>
#include <signal.h>
#include <semaphore.h>

#include "../misc/NewDataTypes.h"
#include "../misc/NewDataTypes.h"

template<typename T>
std::string to_string(const std::vector<T>& vec) {
    std::string str = "[ ";
    for (auto v:vec) {
        str += std::to_string(v) + ", ";
    }
    str += " ]";
    return str;
}

namespace prisoner {
    inline void run(const NewDataTypes::PrisonerBundle &pb) {

        int game_sem_val = 0;
        auto &NN = pb.NN;

        while (sem_getvalue(pb.game_sem, &game_sem_val) != -1 && game_sem_val != 0) {
            sem_wait(pb.in_use_sem);

            std::cout << "Entering crit section\n";

            // Shifting input nodes values
            for (unsigned long i = NN.input_nodes.size()-1; i > 0; i--) {
                NN.input_nodes[i+1] = NN.input_nodes[i];
            }

            NN.input_nodes[0] = pb.board[0];
            std::cout << "Nodes shifted\n";
            std::cout << to_string(NN.input_nodes) <<std::endl;
            std::cout.flush();

            // Calculating hidden nodes

            //for (int i = 0; i < NN.hidden_nodes_count; i++) {
            //    NN.hidden_nodes[i] =0;
            //    int in = 0;
            //    for (const auto w : NN.in2hidden_weights[i]) {
            //        NN.hidden_nodes[i] += w * NN.input_nodes[in];
            //        in++;
            //    }
            //}

            //std::cout << "Hidden nodes done\n";
            //std::cout.flush();

            // Calculating output
            //double out_val = 0;
            //int in = 0;
            //for (const auto w : NN.hidden2out_weights[0]) {
            //    out_val += NN.hidden_nodes[in] * w;
            //    in++;
            //}
            //std::cout << "Output done\n";
            //std::cout.flush();

            //NN.output = (std::tanh(out_val) > 0);

            // Sending response

            NN.output = false;
            std::cout << "KID " << getpid() << " SEND" << std::endl;
            pb.board[1] = NN.output;
            sem_post(pb.in_use_sem);
        }


    }
}
