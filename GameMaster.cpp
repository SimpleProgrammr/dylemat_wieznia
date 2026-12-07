#include <iostream>
#include <random>
#include <algorithm>
#include <signal.h>
#include <fstream>
#include <semaphore.h>
#include <unistd.h>
#include <mqueue.h>
#include <thread>
#include <sys/stat.h>
#include <sys/wait.h>

#include "misc/Array2D.h"
#include "misc/Generators.h"
#include "misc/Intercoms.h"
#include "misc/SignalHandlers.h"
#include "opensource-lib/cpp-properties/PropertiesParser.h"
#include "subproc/Judge.cpp"

using namespace std;

static pmr::map<string, string> RUN_PROPERTIES= {
    // Run properties
        {"prisoners-per-generation","100"},
        {"rounds-limit","200"},
        {"rounds-min","100"},
        {"round-timeout","100"},
        {"max-parallel-games", "50"},
        {"generations-limit","20"},
    // Neural network properties
        {"input-nodes", "5"},
        {"hidden-nodes", "3"},
        {"min-weight", "0.0"},
        {"max-weight", "10.5"}

};

static std::pair<int,int> PAYOUT_TABLE[3];

static void read_payout_table() {
    std::ifstream file("./config/payout_table.txt");
    int l = 0;
    if (!file.is_open()) {
        raise(SIGQUIT);
        cerr << "Error opening file ./config/payout_table.txt \n";
        cerr << "Using default payout table.\n";
    }
    else {
        string line;
        while (!file.eof()) {
            getline(file,line);
            if (line.length() < 3) {
                continue;
            }
            if (line.find_first_of(';') != -1) {
                pair payouts = {line.substr(0,line.find_first_of(';')), line.substr(line.find_first_of(';')+1, line.length())};
                PAYOUT_TABLE[l].first = stoi(payouts.first);
                PAYOUT_TABLE[l].second = stoi(payouts.second);
                l++;
            }
        }
    }

    if (l < 3) {
        PAYOUT_TABLE[0] = {3,3};
        PAYOUT_TABLE[1] = {5,0};
        PAYOUT_TABLE[2] = {1,1};
    }
    file.close();
    cout << "Payout Table" << endl;
    cout << "           | Cooperate |   Defect  \n";
    cout << "-----------------------------------\n";
    cout << " Cooperate |    " << PAYOUT_TABLE[0].first << ',' << PAYOUT_TABLE[0].second << "    |    " << PAYOUT_TABLE[1].second << ',' << PAYOUT_TABLE[1].first<<"    \n";
    cout << "-----------------------------------\n";
    cout << "   Defect  |    " << PAYOUT_TABLE[1].first << ',' << PAYOUT_TABLE[1].second << "    |    " << PAYOUT_TABLE[2].first << ',' << PAYOUT_TABLE[2].second<<"    \n" ;
}

static void read_properties_file() {

    if ( ifstream file("./config/run.properties"); !file.is_open()) {
        cerr << "Error opening file ./config/run.properties \nExiting...";
        exit(404);
    }

    cout << "Loading properties..." << endl;

    const cppproperties::Properties props = cppproperties::PropertiesParser::Read("./config/run.properties");

    const vector<string> names = props.GetPropertyNames();
    for (const auto& name : names) {
        string value = props.GetProperty(name);
        if (RUN_PROPERTIES.contains(name)) {
            RUN_PROPERTIES[name] = value;
        }else {
            cerr << "Unknown properties key: " << name << "=" << value;
            RUN_PROPERTIES.emplace(name,value);
        }
    }
    cout << "Loading completed\n";
}

static void set_errors_handlers() {
    SignalHandlers::setup(SIGQUIT, sigquit_handler);

}

int main() {

    set_errors_handlers();

    read_properties_file();

    read_payout_table();

    Intercoms ic{};
    Generators rdgen{};

    auto scoreboard = Array2D<long int>(stoi(RUN_PROPERTIES["prisoners-per-generation"]));
    auto [ shm_scores, scores_size ] = scoreboard.to_1D_array();

    const auto scoreboard_shm = ic.open_shm("/scoreboard", scores_size * sizeof(long) );
    const auto sb_sem = ic.open_sem("scoreboard-sem",1);

    mq_attr judges_line_attr{};
    judges_line_attr.mq_maxmsg = stoi(RUN_PROPERTIES["max-parallel-games"]) + 1;
    judges_line_attr.mq_msgsize = sizeof(NewDataTypes::Msg2Judge);
    auto judges_line = ic.open_mq("/judges-line", judges_line_attr);


    vector<NewDataTypes::NeuralNetwork> NN_collection;


    const int NN_in_run =stoi(RUN_PROPERTIES["prisoners-per-generation"]);


    // Process launcher
    thread thr([&]() {
        const auto proc_limiter = ic.open_sem("proces-count-limiter", stoi(RUN_PROPERTIES["max-parallel-games"]) );

        const unsigned int runs_reg_size = sizeof(int)*NN_in_run*NN_in_run*2;
        const auto runs_reg_shm = ic.open_shm("/run-reg", runs_reg_size);

        for (int i = 0; i < runs_reg_size/sizeof(int); ++i) {
            static_cast<int*>(runs_reg_shm)[i]=i;
        }

        printArray( static_cast<int*>(runs_reg_shm), runs_reg_size/sizeof(int), 10);
        cout << "-------------(-1)-------------\n";

        // < PID, < RESULT, NN1_ID, NN2_ID > >
        int error_counter = 0;

        int failed_games_counter = 0;

        for (int i = 0; i < NN_in_run*NN_in_run ; i++) {
            if (sem_trywait(proc_limiter) == -1) {
                int res = 0;
                int pid = wait(&res);

                if (res != 0 )
                    failed_games_counter++;

                sem_post(proc_limiter);
                i--;
                continue;

            };

            if (const auto f= fork(); f == 0) {


                //cout << "\nstart fork: " << i <<endl;
                int val = 0;
                sem_getvalue(proc_limiter,&val);
                //cout << "Sem status: " << val << endl;

                NewDataTypes::Msg2Judge msg{};
                uint msg_priority;
                mq_receive(judges_line, reinterpret_cast<char *>(&msg),sizeof(msg),&msg_priority);

                const auto runs_reg = static_cast<int *>(runs_reg_shm);
                auto sc_board = static_cast<long *>(scoreboard_shm);

                //cout << msg.to_string() << endl;
                runs_reg[2*i]=msg.NN1_id;
                runs_reg[2*i+1]=msg.NN2_id;
                //cout << runs_reg[2*i] << ", " <<runs_reg[2*i+1] << endl;

                sem_wait(sb_sem);
                sc_board[msg.NN1_id * NN_in_run + msg.NN2_id] += 100;
                sem_post(sb_sem);


                cout.flush();
                exit(0);
            }else if (f == -1){
                perror("fork");
                cerr << "Unable to create child process"<<endl;
                i--;
                error_counter++;
                if (error_counter > 3) {
                    exit(0);
                }
            }else {
                error_counter -= ( error_counter > 0);
            }
        }

        for (int i = 0; i < stoi(RUN_PROPERTIES["max-parallel-games"]) ; i++) {
            int res = 0;
            auto pid = wait(&res);
            if (res != 0 )
                failed_games_counter++;
            int val = sem_getvalue(proc_limiter, &val);
            sem_post(proc_limiter);

        }



        printArray<int>(static_cast<int*>(runs_reg_shm), runs_reg_size/sizeof(int), 10);
        return;
    });

    for (int i = 0; i < NN_in_run; i++ ) {
        auto NN = NewDataTypes::NeuralNetwork(
                stoi(RUN_PROPERTIES["input-nodes"]),
                stoi(RUN_PROPERTIES["hidden-nodes"])
                );

        NN.gen_all_weights(
             stod(RUN_PROPERTIES["min-weight"]),
            stod(RUN_PROPERTIES["max-weight"])
        );

        NN_collection.push_back( NN );
    }

    int rounds_max = stoi(RUN_PROPERTIES["rounds-limit"]);
    int rounds_min = stoi(RUN_PROPERTIES["rounds-min"]);
    int rounds = rdgen.get_rand_int(rounds_min, rounds_max);

    for (int i = 0; i < NN_collection.size(); ++i) {
        for (int j = 0; j < NN_collection.size(); ++j) {
            auto msg = NewDataTypes::Msg2Judge(i, NN_collection[i],j,NN_collection[j] ,rounds);

            mq_send(judges_line, reinterpret_cast<const char *>(&msg),sizeof(msg),1);
        }
    }

    thr.join();

    cout << "---------------------------------------"<<endl;
    cout << "---------------------------------------"<<endl<<endl;

    scoreboard.import_from_1D_array(static_cast<long*>(scoreboard_shm),scores_size);
    scoreboard.print();

    cout << "---------------------------------------"<<endl<<endl;

    printArray(static_cast<long*>(scoreboard_shm),scores_size, 10);

}