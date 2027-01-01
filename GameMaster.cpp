#include <iostream>
#include <random>
#include <algorithm>
#include <cstring>
#include <signal.h>
#include <fstream>
#include <future>
#include <semaphore.h>
#include <unistd.h>
#include <mqueue.h>
#include <thread>
#include <filesystem>
#include <sys/wait.h>

#include "opensource-lib/cpp-properties/PropertiesParser.h"
#include "misc/Array2D.h"
#include "misc/Generators.h"
#include "misc/Intercoms.h"
#include "subproc/Judge.h"
#include "subproc/Logger.h"

using namespace std;

// Run env variables
static std::map<string, string> RUN_PROPERTIES= {
    // Run properties
        {"prisoners-per-generation","100"},
        {"rounds-limit","200"},
        {"rounds-min","100"},
        {"round-timeout","1"},
        {"max-parallel-games", "50"},
        {"generations-limit","20"},
    // Neural network properties
        {"input-nodes", "5"},
        {"hidden-nodes", "3"},
        {"max-weight", "5.0"},
        {"min-weight", "-5.0"},
        {"max-w-offset", "1"},
        {"min-w-offset", "-1"},
        {"zero-offset", "1"},
};
static std::pair<int,int> PAYOUT_TABLE[3];

//Global variables
static Intercoms IC{};
static Generators RDGEN{};
static int ROUNDS;
static int GENERATIONS_LIMIT;
static int INPUT_NODES;
static int HIDDEN_NODES;
static int ZERO_OFFSET;
static int ROUND_TIMEOUT_SEC;

// Scoreboard
    static Array2D<long> SCOREBOARD;
    static long * SHM_SCOREBOARD_ARR;
    static sem_t * SB_SEM;
    static int CURRENT_GENERATION=1;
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
    sleep(2);
}

static void read_properties_file() {

    if ( ifstream file("./config/run.properties"); !file.is_open()) {
        cerr << "Error opening file ./config/run.properties \nExiting...";
        kill(0, SIGTERM);
        RDGEN.~Generators();
        IC.~Intercoms();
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

static int get_max_mq_len() {
    std::ifstream file("/proc/sys/fs/mqueue/msg_max");
    int value = 0;
    if (!(file >> value)) {
        throw std::runtime_error("cannot read /proc/sys/fs/mqueue/msg_max");
    }
    return value;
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
    SB_SEM = IC.open_sem("/scoreboard-sem",1);

    // Setting up message queues
    mq_attr judges_line_attr{};
    judges_line_attr.mq_maxmsg = min(stoi(RUN_PROPERTIES["max-parallel-games"]) + 1 , get_max_mq_len());
    judges_line_attr.mq_msgsize = sizeof(NewDataTypes::Msg2Judge);
    JUDGES_LINE = IC.open_mq("/judges-line", judges_line_attr);
}

static void set_limits() {
    // Getting Round length
    const int rounds_max = stoi(RUN_PROPERTIES["rounds-limit"]);

    if (rounds_max <=0 ) {
        cerr << "Error in properties file. Exiting";
        perror("set_limits (rounds-limit)");
        RDGEN.~Generators();
        IC.~Intercoms();
        exit(400);
    }

    const int rounds_min = stoi(RUN_PROPERTIES["rounds-min"]);
    if (rounds_min <=0 ) {
        cerr << "Error in properties file. Exiting";
        perror("set_limits (rounds-min)");
        RDGEN.~Generators();
        IC.~Intercoms();
        exit(400);
    }

    if (rounds_min > rounds_max ) {
        cerr << "Error in properties file. Exiting";
        perror("set_limits (rounds-min > round-max)");
        RDGEN.~Generators();
        IC.~Intercoms();
        exit(400);
    }

    GENERATIONS_LIMIT = stoi(RUN_PROPERTIES["generations-limit"]);
    if (GENERATIONS_LIMIT <=0 ) {
        cerr << "Error in properties file. Exiting";
        perror("set_limits (generations-limit)");
        RDGEN.~Generators();
        IC.~Intercoms();
        exit(400);
    }

    if (rounds_max == -1 || rounds_min == -1 || GENERATIONS_LIMIT == -1) {
        cerr<< "Error in properties file. Exiting";
        perror("set_limits (stoi)");
        RDGEN.~Generators();
        IC.~Intercoms();
        exit(errno);
    }

    ROUNDS = RDGEN.get_rand_int(rounds_min, rounds_max);

    INPUT_NODES = stoi(RUN_PROPERTIES["input-nodes"]);
    if (INPUT_NODES <=0 ) {
        cerr << "Error in properties file. Exiting";
        perror("set_limits (input-nodes)");
        RDGEN.~Generators();
        IC.~Intercoms();
        exit(400);
    }

    HIDDEN_NODES = stoi(RUN_PROPERTIES["hidden-nodes"]);
    if (HIDDEN_NODES <=0 ) {
        cerr << "Error in properties file. Exiting";
        perror("set_limits (hidden-nodes)");
        RDGEN.~Generators();
        IC.~Intercoms();
        exit(400);
    }
    ZERO_OFFSET = stoi(RUN_PROPERTIES["zero-offset"]);
    ROUND_TIMEOUT_SEC = stoi(RUN_PROPERTIES["round-timeout"]);
    if (ROUND_TIMEOUT_SEC <= 0 ) {
        cerr << "Error in properties file. Exiting";
        perror("set_limits (round-timeout)");
        RDGEN.~Generators();
        IC.~Intercoms();
        exit(400);
    }

    if (INPUT_NODES == -1 || HIDDEN_NODES == -1 || ROUND_TIMEOUT_SEC == -1) {
        cerr<< "Error in properties file. Exiting";
        perror("set_limits (stoi)");
        RDGEN.~Generators();
        IC.~Intercoms();
        exit(errno);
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
    logger::gen_start_time = chrono::steady_clock::now();
    const int total_games = NN_in_run*(NN_in_run+1)/2;
    int finished_games_counter = 0;
    for (int i = 0; i <  total_games; i++) {
        // Taking dead processes exit codes along keeping limit
        if (sem_trywait(proc_limiter) == -1) {
            int res = 0;
            const int pid = wait(&res);

            if (res != 0 ) {
                cerr << "Judge pid: " << pid << " ended with code " << res << endl;
                failed_games_counter++;
            }

            sem_post(proc_limiter);
            finished_games_counter++;
            i--;
            continue;
        };
        logger::log_scores(SB_SEM, SHM_SCOREBOARD_ARR,NN_in_run,finished_games_counter, total_games, CURRENT_GENERATION, GENERATIONS_LIMIT, ROUNDS);

        // Judges process launching
        if (const auto f= fork(); f == 0) {

            IC.doom();
            judge::run(JUDGES_LINE, SHM_SCOREBOARD_ARR, SB_SEM, NN_in_run, PAYOUT_TABLE, NN_collection, ROUND_TIMEOUT_SEC);

        }
        else if (f == -1){
            // Fork() error handling
            perror("fork");
            cerr << "Unable to create child process" << endl;
            i--;
            error_counter++;
            if (error_counter > 3) {
                kill(0, SIGTERM);
                RDGEN.~Generators();
                IC.~Intercoms();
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

    for (int i = 0; i < stoi(RUN_PROPERTIES["max-parallel-games"]); i++) {
        int res = 0;
        const int pid = wait(&res);

        if ( pid == -1 && errno != ECHILD) {
            perror("wait (awaiting end of judges)"); // real error, not just "no children"
        }else if ( pid == -1) {
            break;
        }
        if (res != 0 ) {
            cerr << "Judge pid: " << pid << " ended with code " << res << endl;
            failed_games_counter++;
        }
        finished_games_counter++;
        logger::log_scores(SB_SEM, SHM_SCOREBOARD_ARR,NN_in_run,finished_games_counter, total_games, CURRENT_GENERATION, GENERATIONS_LIMIT, ROUNDS);
        sem_post(proc_limiter);
    }

    sem_wait(SB_SEM);
    //printArray(SHM_SCOREBOARD_ARR, NN_in_run*NN_in_run, NN_in_run);

    //Rerun section

    // Collecting failed runs for rerun (1 rerun attempt)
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

    sem_post(SB_SEM);

    if (!list_to_rerun.empty()) {
        logger::log("[INF] > Retrying failed games");
        // Rerunning failed games
        for (int i  = 0 ; i < list_to_rerun.size(); i++) {
            // Keeping games limit
            if (sem_trywait(proc_limiter) == -1) {
                int res = 0;
                wait(&res);

                // something brakes again whole run is being killed
                if (res != 0 ) {
                    cerr << ("[ERR] Rerun failed. Fix the environmental issues and try again");
                    kill(0, SIGTERM);
                    RDGEN.~Generators();
                    IC.~Intercoms();
                    exit(res);
                }

                sem_post(proc_limiter);
                i--;
                continue;
            }

            // Forking processes outside main thread ( for speed )
            logger::log("[INF] > Rerun between id " + to_string(list_to_rerun[i].first) + " and id " + to_string(list_to_rerun[i].second));
            logger::log_scores(SB_SEM, SHM_SCOREBOARD_ARR, NN_in_run, i, static_cast<int>(list_to_rerun.size()), CURRENT_GENERATION,GENERATIONS_LIMIT, ROUNDS);

            if (const auto f = fork(); f == 0) {
                IC.doom();
                judge::run(JUDGES_LINE, SHM_SCOREBOARD_ARR, SB_SEM, NN_in_run, PAYOUT_TABLE, NN_collection, ROUND_TIMEOUT_SEC);
            }
            else if (f==-1) {
                perror("fork");
                cerr << "Unable to create child process doing rerun"<<endl;

                kill(0, SIGTERM);
                RDGEN.~Generators();
                IC.~Intercoms();
                exit(errno);
            }
            else {
                // Preparing msg for judge
                const auto nn1_id = list_to_rerun[i].first;
                const auto nn2_id = list_to_rerun[i].second;
                NewDataTypes::Msg2Judge msg{nn1_id, nn2_id, ROUNDS , ZERO_OFFSET};
                mq_send(JUDGES_LINE, reinterpret_cast<const char *>(&msg),sizeof(msg),1);

                wait(nullptr);

            }
        }
        sem_wait(SB_SEM);
        SCOREBOARD.import_from_1D_array(SHM_SCOREBOARD_ARR, NN_in_run * NN_in_run);
        sem_post(SB_SEM);
        for (const auto &v : SCOREBOARD) {
            for ( const auto &c : v) {
                if (c == -1) {
                    cerr << "Rerun process failed the task. Exiting...\n";
                    RDGEN.~Generators();
                    IC.~Intercoms();
                    exit(303);
                }
            }
        }
    }
}

static void on_master_stop(const int sig) {
    signal(sig, SIG_DFL);
    IC.~Intercoms();
    kill(0, sig);   // tylko master rozsyła sygnał
}

int main(int argc, char *argv[]) {


    for (const int s : {SIGINT, SIGTERM, SIGHUP, SIGFPE})
        signal(s, on_master_stop);
    signal(SIGPIPE, SIG_IGN);

    read_properties_file();

    read_payout_table();

    set_limits();

    prepare_ipc();

    // Creating DB for neural networks structures
    vector<NewDataTypes::NeuralNetwork> NN_collection;
    const int NN_in_run =stoi(RUN_PROPERTIES["prisoners-per-generation"]);


    // Get first NN
    NewDataTypes::NeuralNetwork TopOne(INPUT_NODES,HIDDEN_NODES);
    bool file_load_successfully = false;
    if (argc == 3 && strcmp(argv[1], "-i") == 0) {
        string file_name = argv[2];

        ifstream savedNN(file_name);
        if (savedNN.is_open()) {
            string line;
            if (!(savedNN >> line)) {
                goto File_Error;
            }
            auto vec = split(line, "/");
            if (vec.size() == 2) {
                if (stoi(vec[0]) == INPUT_NODES && stoi(vec[1]) == HIDDEN_NODES) {
                    for (auto &v : TopOne.in2hidden_weights.weights) {
                        for (auto &w : v) {
                            if (!(savedNN >> w)) {
                                goto File_Error;
                            }
                        }
                    }

                    for (auto &v : TopOne.hidden2out_weights.weights) {
                        for (auto &w : v) {
                            if (!(savedNN >> w)) {
                                goto File_Error;
                            }
                        }
                    }
                    file_load_successfully = true;
                }
            }
        }
        else {
        File_Error:
            TopOne.in2hidden_weights.weights.wipe(0);
            TopOne.hidden2out_weights.weights.wipe(0);
            cerr << "Unable to open or read file: " << argv[2] << endl;
            perror("ifstream");
            cerr.flush();
            cout.flush();
            sleep(10);
        }
    }


    if (!file_load_successfully) {
        TopOne.gen_all_weights(
             stod(RUN_PROPERTIES["min-weight"]),
            stod(RUN_PROPERTIES["max-weight"])
            );
    }

    logger::sim_start_time = std::chrono::steady_clock::now();
    while (CURRENT_GENERATION <= GENERATIONS_LIMIT) {
        // Generate whole generation
        NN_collection.clear();
        NN_collection.push_back(TopOne);


        // Cleaning scoreboard
        SCOREBOARD.wipe();
        sem_wait(SB_SEM);
        for (int i = 0; i < SCOREBOARD.width*SCOREBOARD.height; ++i) {
            SHM_SCOREBOARD_ARR[i]=-1;
        }
        sem_post(SB_SEM);


        for (int i = 1; i < NN_in_run; ++i) {
            auto tmpNN = TopOne;
            tmpNN.apply_random_offset(
                stod(RUN_PROPERTIES["min-w-offset"]),
                stod(RUN_PROPERTIES["max-w-offset"]),
                RDGEN
            );
            NN_collection.push_back(tmpNN);
        }



        // Run Dispatcher
        thread dispatcher(judges_dispatcher, NN_collection, NN_in_run);

        // Sending packets to judges
        for (int i = 0; i < NN_in_run; ++i) {
            for (int j = 0; j < NN_in_run; ++j) {
                NewDataTypes::Msg2Judge msg(i,j, ROUNDS, ZERO_OFFSET);
                int r = mq_send(JUDGES_LINE, reinterpret_cast<const char *>(&msg),sizeof(msg),1);
                if (r == -1) {
                    perror("mq_send");
                }
                mq_attr attr{};
                mq_getattr(JUDGES_LINE, &attr);

                if ( i == j)
                    break;
            }
        }
        if (dispatcher.joinable())
            dispatcher.join();

        SCOREBOARD.import_from_1D_array(SHM_SCOREBOARD_ARR, SCOREBOARD.width*SCOREBOARD.height);
        //SCOREBOARD.print();


        // Getting best NN
        long max_score = 0;
        vector<std::pair<int, long>> leaderboard;
        for (int i = 0; i < SCOREBOARD.height; i++) {
            auto &v = SCOREBOARD[i];
            for (auto &c : v) {
                if (c == -1) c = 0;
            }
            long score = accumulate(v.begin(), v.end(), 0L);
            leaderboard.emplace_back(i, score );
            max_score = max(max_score, score);
        }
        ranges::sort(leaderboard, [](const pair<int, long> &a, const pair<int, long> &b){
            return a.second > b.second;
        });
        auto [winner_id, winner_score] = leaderboard[0];
        logger::log("[INF] Winner ID " + to_string(winner_id) + " ( " + to_string( winner_score) + " pts. )" );
        TopOne = NN_collection[winner_id];

        CURRENT_GENERATION++;
        //sleep(1);
    }


    // Saving winner

    if (CURRENT_GENERATION == GENERATIONS_LIMIT) {
        time_t timestamp;
        time(&timestamp);

        string save_file_name = ctime(&timestamp);
        save_file_name.pop_back();
        ranges::replace(save_file_name, ' ', '-');
        ranges::replace(save_file_name, ':', '.');
        save_file_name += ".nn" ;

        ofstream save(save_file_name.c_str());

        if (save.is_open()) {
            save.clear();

            save << INPUT_NODES << "/" << HIDDEN_NODES << endl;
            for (const auto &v : TopOne.in2hidden_weights.weights) {
                for (const auto &c : v) {
                    if (!(save << c << " ")) {
                        goto Saving_Error;
                    }
                }
                if(!(save << endl)){
                    goto Saving_Error;
                }
            }

            for (const auto &v : TopOne.hidden2out_weights.weights) {
                for (const auto &c : v) {
                    if (!(save << c << " ")) {
                        goto Saving_Error;
                    }
                }
                if(!(save << endl)){
                    goto Saving_Error;
                }
            }


        }else{

            Saving_Error:
                std::cerr << "Failed to save winner to file: " << save_file_name << std::endl;
            perror("ofstream");

            save.clear();
            save.close();

            namespace fs = std::filesystem;
            if (fs::exists(save_file_name)) {
                fs::remove(save_file_name);
            }
        }
        save.close();
    }
    // Exit
    wait(nullptr);
    return 0;

}
