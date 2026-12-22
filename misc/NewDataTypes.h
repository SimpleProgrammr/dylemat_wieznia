#pragma once

#include <semaphore.h>

#include "./Array2D.h"
#include "Generators.h"


class NewDataTypes {
    public:
    
    struct Weights{

    public:
        Array2D<double> weights;

        int width;
        int height;
        Weights(int h, int w);


        [[nodiscard]] std::vector<double>& operator[](int i);
        void set_weight(int h, int w, double val);
        void set_weights(const Array2D<double> &vals);
        void set_random_weights(double min, double max);

    };

    struct NeuralNetwork{
        int input_nodes_count;

        Weights in2hidden_weights;

        int hidden_nodes_count;

        Weights hidden2out_weights;

        NeuralNetwork(int input_nodes_count, int hidden_nodes_count);

        void gen_all_weights(double min, double max);
        void set_input_weights(const Weights &weights);
        void set_output_weights(const Weights &weights);
        void apply_offsets( Weights &in2hidden, Weights &hidden2out);
        void apply_random_offset(double min_offset, double max_offset, Generators &gen);

        NeuralNetwork & operator=(const NeuralNetwork &other) = default;

        [[nodiscard]] std::string to_string() const;
    };

    struct Msg2Judge {
        int NN1_id;
        NeuralNetwork NN1;
        int NN2_id;
        NeuralNetwork NN2;
        int rounds_limit;
        int zero_offset{}; // Zero multiplied by anything still is zero so the offset fixes it

        Msg2Judge();
        Msg2Judge(
        int NN1_id,
        const NeuralNetwork& NN1,
        int NN2_id,
        const NeuralNetwork& NN2,
        int rounds_limit,
        int zero_offset);

        [[nodiscard]] std::string to_string() const;
    };

    struct PrisonerBundle {
        NeuralNetwork *NN{};
        sem_t * run_game_sem{};
        sem_t * start_game_sem{};
        sem_t * response_ready{};
        sem_t * response_flag{};
        const char * pipe_name{};

        void print() const;
    };
};

