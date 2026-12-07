#include <iostream>
#include <random>
#include <algorithm>
#include <signal.h>
#include <fstream>
#include <semaphore.h>
#include <unistd.h>
#include <mqueue.h>
#include <thread>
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
        kill(0, SIGTERM);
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

    // Getting Round length
    int rounds_max = stoi(RUN_PROPERTIES["rounds-limit"]);
    int rounds_min = stoi(RUN_PROPERTIES["rounds-min"]);
    int rounds = rdgen.get_rand_int(rounds_min, rounds_max);

    // Setting scoreboard
    auto scoreboard = Array2D<long int>(stoi(RUN_PROPERTIES["prisoners-per-generation"]));
    auto [ shm_scores, scores_size ] = scoreboard.to_1D_array();
    const auto scoreboard_shm = static_cast<long *>( ic.open_shm("/scoreboard", scores_size * sizeof(long) ) );
    // Filling scoreboard with -1 for easy fail tracking
    for (int i = 0; i < scores_size; ++i) {
        scoreboard_shm[i]=-1;
    }
    // Scoreboard semaphore
    const auto sb_sem = ic.open_sem("scoreboard-sem",1);

    // Setting up message queues
    mq_attr judges_line_attr{};
    judges_line_attr.mq_maxmsg = stoi(RUN_PROPERTIES["max-parallel-games"]) + 1;
    judges_line_attr.mq_msgsize = sizeof(NewDataTypes::Msg2Judge);
    auto judges_line = ic.open_mq("/judges-line", judges_line_attr);

    // Creating DB of neural networks packages
    vector<NewDataTypes::NeuralNetwork> NN_collection;
    const int NN_in_run =stoi(RUN_PROPERTIES["prisoners-per-generation"]);


    // Judges process launcher
    thread thr([&]() {
        //Setting simultaneous processes limit
        const auto proc_limiter = ic.open_sem("proces-count-limiter", stoi(RUN_PROPERTIES["max-parallel-games"]) );

        // Errors counters for limited retries
        int error_counter = 0;
        int failed_games_counter = 0;

        // Processes staring
        for (int i = 0; i < NN_in_run*NN_in_run ; i++) {
            // Taking dead processes exit codes along keeping limit
            if (sem_trywait(proc_limiter) == -1) {
                int res = 0;
                wait(&res);

                if (res != 0 )
                    failed_games_counter++;

                sem_post(proc_limiter);
                i--;
                continue;
            };

            // Judges process launching
            if (const auto f= fork(); f == 0) {
                // TODO: Testing for now
                judge::run(judges_line, scoreboard_shm, sb_sem, NN_in_run);
            }
            else if (f == -1){
                // Fork() error handling
                perror("fork");
                cerr << "Unable to create child process"<<endl;
                i--;
                error_counter++;
                if (error_counter > 3) {
                    kill(0, SIGTERM);
                    exit(errno);
                }
                // Retry to launch subprocess
            }
            else {
                // Taking back error count if it runs smoothly again
                error_counter -= ( error_counter > 0);
            }
        }

        // Awaiting all sub processes to end
        for (int i = 0; i < stoi(RUN_PROPERTIES["max-parallel-games"]) ; i++) {
            int res = 0;
            wait(&res);
            if (res != 0 )
                failed_games_counter++;
            int val = sem_getvalue(proc_limiter, &val);
            sem_post(proc_limiter);

        }

        //Rerun section
        if (failed_games_counter > 0) {
            // Collecting failed runs for rerun (1 rerun attempt)
            sem_wait(sb_sem);
            printArray(scoreboard_shm, NN_in_run*NN_in_run, NN_in_run);
            auto list_to_rerun = vector< std::pair<int,int> >();
            for (int i = 0; i < NN_in_run; ++i) {
                for (int j = 0; j < NN_in_run; ++j) {
                    if (scoreboard_shm[NN_in_run*i+j] == -1) {
                        list_to_rerun.emplace_back(i,j);
                    }
                }
            }
            if (failed_games_counter < list_to_rerun.size()) {
                cerr << "Unknown difference in failed processes. Exiting...";
                kill(0, SIGTERM);
                exit(-1);
            }

            sem_post(sb_sem);

            // Rerunning failed games
            for (int i  = 0 ; i < list_to_rerun.size(); i++) {
                // Keeping games limit
                if (sem_trywait(proc_limiter) == -1) {
                    int res = 0;
                    wait(&res);

                    // something brakes again whole run is being killed
                    if (res != 0 ) {
                        cerr << "Rerun failed. Fix the environmental issues and try again\n";
                        kill(0, SIGTERM);
                        exit(res);
                    }

                    sem_post(proc_limiter);
                    i--;
                    continue;
                }

                // Forking processes outside main thread ( for speed )
                if (const auto f = fork(); f == 0) {
                    judge::run(judges_line, scoreboard_shm, sb_sem, NN_in_run);
                }
                else if (f==-1) {
                    perror("fork");
                    cerr << "Unable to create child process doing rerun"<<endl;
                    kill(0, SIGTERM);
                    exit(errno);
                }
                else {
                    // Preparing msg for judge
                    const auto nn1_id = list_to_rerun[i].first;
                    const auto nn2_id = list_to_rerun[i].second;
                    NewDataTypes::Msg2Judge msg{nn1_id,NN_collection[nn1_id], nn2_id, NN_collection[nn2_id], rounds };
                    mq_send(judges_line, reinterpret_cast<const char *>(&msg),sizeof(msg),1);

                    int res = 0;
                    wait(&res);
                    if (res != 0 ) {
                        cerr << "Rerun process failed the task. Exiting...\n";
                        kill(0, SIGTERM);
                        exit(res);
                    }
                }
            }
        }
        return;
    });

    // Creating weights for NNs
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

    // Sending all possible combinations via Message Queue
    for (int i = 0; i < NN_collection.size(); ++i) {
        for (int j = 0; j < NN_collection.size(); ++j) {
            auto msg = NewDataTypes::Msg2Judge(i, NN_collection[i],j,NN_collection[j] ,rounds);

            mq_attr attr{};
            mq_getattr(judges_line,&attr);
            cout << attr.mq_curmsgs << endl;
            cout.flush();

            mq_send(judges_line, reinterpret_cast<const char *>(&msg),sizeof(msg),1);
        }
    }

    // Sync with thread
    thr.join();

    cout << "---------------------------------------"<<endl;
    cout << "---------------------------------------"<<endl<<endl;

    scoreboard.import_from_1D_array(static_cast<long*>(scoreboard_shm),scores_size);
    scoreboard.print();

    cout << "---------------------------------------"<<endl<<endl;

    printArray(static_cast<long*>(scoreboard_shm),scores_size, 10);

}