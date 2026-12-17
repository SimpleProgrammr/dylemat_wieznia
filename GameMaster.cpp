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

#include "opensource-lib/cpp-properties/PropertiesParser.h"
#include "misc/Array2D.h"
#include "misc/Generators.h"
#include "misc/Intercoms.h"
#include "subproc/Judge.h"

void SignalsSetup(const int signal, void handler(int)) {

    struct sigaction sa{};
    sa.sa_handler = handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    if (sigaction(signal, &sa, nullptr) == -1) {
        if (errno != EINVAL) {
            perror(("Sigaction for " + std::to_string(signal) + " failed").c_str());
            exit(SIGABRT);
        }
    }

}

void sigquit_handler(const int s) {
    std::cerr << "Got a sigquit. See ya...";
    exit(s);
}

using namespace std;

// Run env variables
static std::map<string, string> RUN_PROPERTIES= {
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
        {"max-weight", "5.0"},
        {"min-weight", "-5.0"},
        {"max-w-offset", "1"},
        {"min-w-offset", "-1"},
};
static std::pair<int,int> PAYOUT_TABLE[3];

//Global variables
static Intercoms IC{};
static Generators RDGEN{};
static int ROUNDS;
static int GENERATIONS_LIMIT;
// Scoreboard
    static Array2D<long> SCOREBOARD;
    static long * SHM_SCOREBOARD_ARR;
    static sem_t * SB_SEM;
// Judges Message Line
    static mqd_t JUDGES_LINE;

static void read_payout_table() {
    std::ifstream file("./config/payout_table.txt");
    int l = 0;
    if (!file.is_open()) {
        cerr << "Error opening file ./config/payout_table.txt \n"
            << "Using default payout table.\n";
        raise(SIGQUIT);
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
    SignalsSetup(SIGQUIT, sigquit_handler);
}

static void prepare_ipc() {
    // Setting scoreboard
    SCOREBOARD = Array2D<long int>(stoi(RUN_PROPERTIES["prisoners-per-generation"]));
    SHM_SCOREBOARD_ARR = static_cast<long *>( IC.open_shm("/scoreboard", SCOREBOARD.width*SCOREBOARD.height * sizeof(long) ) );
    // Filling scoreboard with -1 for easy fail tracking
    for (int i = 0; i < SCOREBOARD.width*SCOREBOARD.height; ++i) {
        SHM_SCOREBOARD_ARR[i]=-1;
    }
    // Scoreboard semaphore
    SB_SEM = IC.open_sem("scoreboard-sem",1);

    // Setting up message queues
    mq_attr judges_line_attr{};
    judges_line_attr.mq_maxmsg = stoi(RUN_PROPERTIES["max-parallel-games"]) + 1;
    judges_line_attr.mq_msgsize = sizeof(NewDataTypes::Msg2Judge);
    JUDGES_LINE = IC.open_mq("/judges-line", judges_line_attr);
}

static void set_limits() {
    // Getting Round length
    const int rounds_max = stoi(RUN_PROPERTIES["rounds-limit"]);
    const int rounds_min = stoi(RUN_PROPERTIES["rounds-min"]);
    GENERATIONS_LIMIT = stoi(RUN_PROPERTIES["generations-limit"]);

    if (rounds_max == -1 || rounds_min == -1 || GENERATIONS_LIMIT == -1) {
        cerr<< "Error in properties file. Exiting";
        perror("stoi");
        exit(errno);
    }

    ROUNDS = RDGEN.get_rand_int(rounds_min, rounds_max);

}

static void generate_random_NNs(vector<NewDataTypes::NeuralNetwork> &NN_collection, const int NN_in_run) {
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
}

static void judges_dispatcher(const vector<NewDataTypes::NeuralNetwork> &NN_collection, const int NN_in_run) {
    //Setting simultaneous processes limit
    const int proc_limit = stoi(RUN_PROPERTIES["max-parallel-games"]);
    const auto proc_limiter = IC.open_sem("process-count-limiter", proc_limit );

    // Errors counters for limited retries
    int error_counter = 0;
    int failed_games_counter = 0;

    // Processes staring
    int counter = 0;
    for (int i = 0; i < NN_in_run*(NN_in_run+1)/2 ; i++) {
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
            judge::run(JUDGES_LINE, SHM_SCOREBOARD_ARR, SB_SEM, NN_in_run, PAYOUT_TABLE);
            exit(0);
        }
        else if (f == -1){
            // Fork() error handling
            perror("fork");
            cerr << "Unable to create child process" << endl;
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
            counter ++;
        }
    }
    cout << "Judges dispatched. There is " << counter << " of them\n";

    // Awaiting all sub processes to end
    for (int i = 0; i < stoi(RUN_PROPERTIES["max-parallel-games"]) ; i++) {
        int res = 0;
        wait(&res);
        if (res != 0 )
            failed_games_counter++;
        sem_post(proc_limiter);

    }

    //Rerun section
    if (failed_games_counter > 0) {
        // Collecting failed runs for rerun (1 rerun attempt)
        sem_wait(SB_SEM);
        cerr << "Retrying failed games\n";
        printArray(SHM_SCOREBOARD_ARR, NN_in_run*NN_in_run, NN_in_run);
        auto list_to_rerun = vector< std::pair<int,int> >();
        for (int i = 0; i < NN_in_run; ++i) {
            for (int j = 0; j < NN_in_run; ++j) {
                if (SHM_SCOREBOARD_ARR[NN_in_run*i+j] == -1) {
                    list_to_rerun.emplace_back(i,j);
                }
                if (i == j)
                    break;
            }
        }
        if (failed_games_counter < list_to_rerun.size()) {
            cerr << "Unknown difference in failed processes. Exiting...";
            kill(0, SIGTERM);
            exit(-1);
        }

        sem_post(SB_SEM);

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
                judge::run(JUDGES_LINE, SHM_SCOREBOARD_ARR, SB_SEM, NN_in_run, PAYOUT_TABLE);
                exit(0);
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
                NewDataTypes::Msg2Judge msg{nn1_id,NN_collection[nn1_id], nn2_id, NN_collection[nn2_id], ROUNDS };
                mq_send(JUDGES_LINE, reinterpret_cast<const char *>(&msg),sizeof(msg),1);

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
}

int main() {

    set_errors_handlers();

    read_properties_file();

    read_payout_table();

    set_limits();

    prepare_ipc();

    // Creating DB of neural networks packages
    vector<NewDataTypes::NeuralNetwork> NN_collection;
    const int NN_in_run =stoi(RUN_PROPERTIES["prisoners-per-generation"]);

    int curr_gen = 0;

    while (curr_gen < GENERATIONS_LIMIT) {
        if (curr_gen == 0)
            // Start simulation
            generate_random_NNs(NN_collection, NN_in_run);
        else {
            //Prepare next round

            auto gen_scores = vector<pair<long,int>>(NN_in_run);
            // Getting summarized points
            for (int i = 0; i < NN_in_run; i++) {
                gen_scores.emplace_back(std::accumulate(
                   SCOREBOARD[i].begin(),
                   SCOREBOARD[i].end(),
                   0L
                ),i);
            }
            // Getting a winner
            long points = -1;
            int id = -1;
            for (const auto [pts, nn_id] : gen_scores) {
                if (pts > points) {
                    points = pts;
                    id = nn_id;
                }
            }
            if ( id == -1) {
                cerr << "Error occurred in generation " << curr_gen << ". \n"
                     << "Runtime error found during preparement to next generation. Exiting...\n";
            }
            const auto win_nn = NN_collection[id];
            bool first = true;

            cout << "--------------------------------------------------\n";
            cout << "Winner of gen "<< curr_gen << " is NN " << id << endl;
            cout << "--------------------------------------------------\n";

            const double max_offset = stod(RUN_PROPERTIES["max-w-offset"]);
            const double min_offset = stod(RUN_PROPERTIES["min-w-offset"]);
            auto in2hidd_offsets = NewDataTypes::Weights(
                stoi(RUN_PROPERTIES["input-nodes"]),
                stoi(RUN_PROPERTIES["hidden-nodes"])
            );
            auto hidd2out_offsets = NewDataTypes::Weights(
                stoi(RUN_PROPERTIES["hidden-nodes"]),
                1
            );

            for ( auto &nn : NN_collection) {
                nn = win_nn;
                if (first) {
                    first = false;
                    continue;
                }
                RDGEN.fill_2D_array<double>( in2hidd_offsets.weights ,max_offset, min_offset );
                RDGEN.fill_2D_array<double>( hidd2out_offsets.weights ,max_offset, min_offset );
                nn.apply_offsets(in2hidd_offsets, hidd2out_offsets);
            }

            for (int i = 0; i < SCOREBOARD.width*SCOREBOARD.height; ++i) {
                SHM_SCOREBOARD_ARR[i]=-1;
            }


        }
        // Judges process launched
        thread thr(judges_dispatcher,NN_collection, NN_in_run);

        // Sending all possible combinations via Message Queue
        for (int i = 0; i < NN_collection.size(); ++i) {
            for (int j = 0; j < NN_collection.size(); ++j) {
                auto msg = NewDataTypes::Msg2Judge(i, NN_collection[i],j,NN_collection[j], ROUNDS);

                int r = mq_send(JUDGES_LINE, reinterpret_cast<const char *>(&msg),sizeof(msg),1);
                if (r == -1) {
                    perror("mq_send");
                }
                cout << "Msg sent with code: " << r <<endl;
                mq_attr attr{};
                mq_getattr(JUDGES_LINE, &attr);
                cout << "Msgs in queue: " << attr.mq_curmsgs << endl;
                if ( i == j)
                    break;
            }
        }

        // Sync with thread
        thr.join();

        //cout << "---------------------------------------"<<endl;
        //cout << "---------------------------------------"<<endl<<endl;

        SCOREBOARD.import_from_1D_array(SHM_SCOREBOARD_ARR, SCOREBOARD.width*SCOREBOARD.height);
        SCOREBOARD.print();

        curr_gen++;
    }
}
