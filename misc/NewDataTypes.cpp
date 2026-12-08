//
// Created by Elmo on 23/11/2026.
//

#include <utility>

#include "./NewDataTypes.h"

#include "Generators.h"

NewDataTypes::Weights::Weights(int h , int w) : width(w), height(h) {
    this->weights = new Array2D<double>(height  , width);
}

std::vector<double> NewDataTypes::Weights::operator[](const int i) const {
    return this->weights->get(i);
}

void NewDataTypes::Weights::set_weight(const int h, const int w, const double val) const {
    this->weights->set(h, w, val);
}

void NewDataTypes::Weights::set_weights(Array2D<double> *vals) {
    this->weights = vals;
}

void NewDataTypes::Weights::set_random_weights(const double min, const double max) const {
    auto gen = Generators();
    gen.fill_2D_array(this->weights, min, max);
}

NewDataTypes::NeuralNetwork::NeuralNetwork(const int input_nodes_count, const int hidden_nodes_count) : in2hidden_weights(input_nodes_count, hidden_nodes_count),
    hidden2out_weights(hidden_nodes_count,1),
    output(false) {
    this->input_nodes_count = input_nodes_count;
    this->input_nodes = std::vector<int>(this->input_nodes_count);


    this->hidden_nodes_count = hidden_nodes_count;
    this->hidden_nodes = std::vector<int>(this->hidden_nodes_count);
}

void NewDataTypes::NeuralNetwork::gen_all_weights(double min, double max) {
    this->in2hidden_weights = NewDataTypes::Weights(this->input_nodes_count,this->hidden_nodes_count);
    this->in2hidden_weights.set_random_weights(min, max);

    this->hidden2out_weights = NewDataTypes::Weights(this->hidden_nodes_count,1);
    this->hidden2out_weights.set_random_weights(min,max);
}


void NewDataTypes::NeuralNetwork::set_input_weights(Weights weights) {
    in2hidden_weights = weights;
}

void NewDataTypes::NeuralNetwork::set_output_weights(Weights weights) {
    hidden2out_weights = weights;
}

void NewDataTypes::NeuralNetwork::apply_offsets(const Weights in2hidden, const Weights hidden2out) const {

    int i = 0 , j = 0;
    for ( auto &v : *this->in2hidden_weights.weights) {
        for ( auto &w : v) {
            w += in2hidden[i][j];
            j++;
        }
        i++;
        j=0;
    }
    for (int i = 0; i < this->hidden2out_weights.height; i++) {
        for (int j = 0; i < this->hidden2out_weights.width; j++) {
            this->in2hidden_weights[i][j] += hidden2out[i][j];
        }
    }
}

std::string NewDataTypes::NeuralNetwork::to_string() const {
    std::string msg = "\tInputs: " + std::to_string(this->input_nodes_count) +
            "\n\tHidden: " + std::to_string(this->hidden_nodes_count) +
            "\n\tOutputs: 1";
    return msg;
}

NewDataTypes::Msg2Judge::Msg2Judge() : NN1(0,0), NN2(0,0) {
    this->NN1_id = 0;
    this->NN2_id = 0;
    this->rounds_limit = 0;
}

NewDataTypes::Msg2Judge::Msg2Judge(int NN1_id, NeuralNetwork NN1,int NN2_id, NeuralNetwork NN2, long rounds_limit):
        NN1_id(NN1_id), NN1(std::move(NN1)),
        NN2_id(NN2_id), NN2(std::move(NN2)),
        rounds_limit((rounds_limit)) {};

std::string NewDataTypes::Msg2Judge::to_string() const {
    std::string msg = "\nNeural network 1:\n\tID: " + std::to_string(this->NN1_id)
                           + "\n" + this->NN1.to_string() +
                      "\nNeural network 2:\n\tID: " + std::to_string(this->NN2_id)
                           + "\n" + this->NN2.to_string() +
                      "\nRounds limit: " + std::to_string(this->rounds_limit) + "\n\n";
    return msg;
}




