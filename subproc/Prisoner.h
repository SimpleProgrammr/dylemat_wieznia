
#pragma once

#include <complex>
#include <signal.h>
#include <semaphore.h>
#include <sys/prctl.h>

#include "Judge.h"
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

template<typename T>
void reset_vector(std::vector<T>& vec, const T value = 0) {
    for (auto &v:vec) {
        v = value;
    }
}

    inline volatile sig_atomic_t STOP = 0;
    inline void on_stop(const int s) { STOP = s; }

namespace prisoner {

    inline void run(const NewDataTypes::PrisonerBundle &pb) {

        prctl(PR_SET_PDEATHSIG, SIGTERM);   // giń razem z sędzią
        for (const int s : {SIGINT, SIGTERM, SIGHUP}) signal(s, SIG_DFL);

        int game_sem_val = 0;
        const auto NN = pb.NN;

        //std::cout << "Input weights\n";
        //NN->in2hidden_weights.weights.print();

        //std::cout << "Hidden weights\n";
        //NN->hidden2out_weights.weights.print();


        sem_post(pb.response_ready);


        const int input_pipe = open(pb.pipe_name, O_RDONLY);
        if (input_pipe < 0) {
            std::cerr << "Error opening pipe " << pb.pipe_name << std::endl;
            perror("open");
            exit(errno);
        }

        std::vector<double> input_nodes(pb.NN.input_nodes_count);
        std::vector<double> hidden_nodes(pb.NN.hidden_nodes_count);



        while (sem_getvalue(pb.run_game_sem, &game_sem_val) != -1 && game_sem_val != 0) {
            //std::cout << "KID > " << getpid() << " < WAITS" << std::endl;
            sem_wait(pb.start_game_sem);
            //std::cout << "KID > " << getpid() << " < ROUND" << std::endl;
            //std::cout.flush();

            int value;
            const ssize_t n = read(input_pipe, &value, sizeof(value));
            if (n == 0) break;                       // judge closed the pipe: game over
            if (n < 0) { perror("read"); exit(1); }



            //std::cout.flush();


            //std::cout << "Entering math section\n";

            // Shifting input nodes values
            for (size_t i = input_nodes.size(); i-- > 1; ) {
                input_nodes[i] = input_nodes[i - 1];
            }
            if (!input_nodes.empty()) input_nodes[0] = value;
            //std::cout << "KID << " << getpid() <<" < Input nodes shifted" << to_string(input_nodes)<<"\n";
           // std::cout.flush();


            // Calculating hidden nodes
            //std::cout << "KID << " << getpid() <<" < Reset Hidden values" << "\n";
            reset_vector(hidden_nodes);
            //std::cout << "KID << " << getpid() <<" < Values reset done" << "\n";
            //std::cout << "KID << " << getpid() <<" < Calculating hidden values" << "\n";

            //std::cout << "KID << " << getpid() <<" < Input nodes size: [ " << NN->in2hidden_weights.height  << ", " << NN->in2hidden_weights.width << " ]\n";
            //std::cout << "KID << " << getpid() <<" < Hidden nodes size: [ " << NN->hidden2out_weights.height  << ", " << NN->hidden2out_weights.width << " ]\n";

            auto in_weights = NN.in2hidden_weights;
            auto out_weights = NN.hidden2out_weights;

            for (int in = 0; in < input_nodes.size(); in++) {
                //std::cout << "KID << " << getpid() <<" < IN="<<in << "\n";

                for (int hid = 0; hid < NN.hidden_nodes_count; ++hid) {
                    //std::cout << "KID << " << getpid() <<" < HID="<<hid << "\n";
                    hidden_nodes[hid] += input_nodes[in] * in_weights[in][hid];
                }
            }
            //std::cout << "KID << " << getpid() <<" < Hidden nodes values: " << to_string(hidden_nodes)<<"\n";
            //std::cout.flush();


            // Calculating output
            double out_node = 0;

            for (int hid = 0; hid < NN.hidden_nodes_count; hid++) {
                out_node += hidden_nodes[hid] * out_weights[hid][0];
            }
            //std::cout << "KID > " << getpid() << " < Output node value: " << out_node << std::endl;
            //std::cout.flush();

            // Sending response
            const int output = std::tanh(out_node) > 0;
            int sem_val = 0;
            sem_getvalue(pb.response_flag, &sem_val);

            if (sem_val == -1 || sem_val > 1 || sem_val < 0) {
                std::cout << "Error during sem_getvalue or value outside of range (" << sem_val << ")\n";
                perror("sem_getvalue");
                break;
            }
            if ((sem_val) != static_cast<int>(output)) {
                if (output) {
                    sem_post(pb.response_flag);
                }
                else {
                    sem_wait(pb.response_flag);
                }
            }
            //std::cout << "KID " << getpid() << " SENT " << output << " ( " << out_node << " )" << std::endl;
            sem_post(pb.response_ready);
        }
        close(input_pipe);

    }
}


