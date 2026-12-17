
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
    inline void run(NewDataTypes::PrisonerBundle &pb) {
        int game_sem_val = 0;
        auto &NN = pb.NN;
        const int input_pipe = open(pb.pipe_name.c_str(), O_RDONLY);
        if (input_pipe < 0) {
            std::cerr << "Error opening pipe " << pb.pipe_name << std::endl;
            perror("open");
            exit(errno);
        }

        while (sem_getvalue(pb.run_game_sem, &game_sem_val) != -1 && game_sem_val != 0) {
            sem_wait(pb.start_game_sem);

            int value;
            if (const ssize_t n = read(input_pipe, &value, sizeof(value)); n != sizeof(value)) {
                perror("read");

                std::cerr << "Error reading " << pb.pipe_name << std::endl;
                sleep(10);
                exit(errno);

            }
            NN.input_nodes[0] = (value);


            std::cout << "Entering math section\n";

            // Shifting input nodes values
            //for (unsigned long i = NN.input_nodes.size()-1; i > 0; i--) {
            //    NN.input_nodes[i+1] = NN.input_nodes[i];
            //}
            std::cout << "Nodes shifted\nInput: " << to_string(NN.input_nodes) <<std::endl;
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
            int sem_val =0;
            sem_getvalue(pb.response_flag, &sem_val);

            if (sem_val == -1 || sem_val > 1 || sem_val < 0) {
                std::cout << "Error during sem_getvalue or value outside of range (" << sem_val << ")\n";
                perror("sem_getvalue");
                break;
            }
            if ((sem_val) != static_cast<int>(NN.output)) {
                if (NN.output) {
                    sem_post(pb.response_flag);
                }
                else {
                    sem_wait(pb.response_flag);
                }
            }


            std::cout << "KID " << getpid() << " SEND" << std::endl;
            sem_post(pb.response_ready);
        }
        close(input_pipe);

    }
}


