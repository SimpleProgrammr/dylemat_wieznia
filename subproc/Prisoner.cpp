# pragma once
#include <semaphore.h>

#include "../misc/NewDataTypes.h"
#include "../misc/SignalHandlers.cpp"

namespace prisoner {
    bool play = true;

    void sigterm_handler(int s) {
        play = false;
    }

    static void run(NewDataTypes::NeuralNetwork &NN,
                    const int in_pipe,
                    const int out_pipe) {

        SignalHandlers::setup(SIGTERM, sigterm_handler );

        while (play) {
            for (unsigned long i = NN.input_nodes.size()-1; i > 0; i--) {
                NN.input_nodes[i+1] = NN.input_nodes[i];
            }
            read(in_pipe, &NN.input_nodes[0], sizeof(int));



        }



        close(in_pipe);
        close(out_pipe);
        exit(0);
    }
}
