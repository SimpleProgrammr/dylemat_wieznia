#include <iostream>
#include <random>
#include <algorithm>
#include <signal.h>
#include <fstream>
#include <semaphore.h>
#include <unistd.h>
#include <mqueue.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <sys/mman.h>

#include "misc/Array2D.h"
#include "misc/Generators.h"
#include "misc/Intercoms.h"
#include "misc/SignalHandlers.h"
#include "opensource-lib/cpp-properties/PropertiesParser.h"
#include "subproc/Judge.cpp"

using namespace std;

static pmr::map<string, string> RUN_PROPERTIES= {
    // Run properties
    {"max-prisoners-processes","100"},
    {"prisoners-per-generation","100"},
    {"rounds-limit","200"},
    {"rounds-min","100"},
    {"round-timeout","100"},
    {"max-parallel-games", "50"},
    {"generations-limit","20"},
    // Neural network properties
    {"input-nodes", "5"},
    {"hidden-nodes", "3"},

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

    auto scoreboard = Array2D<long int>(stoi(RUN_PROPERTIES["prisoners-per-generation"]));
    auto [shm_scores, scores_size] = scoreboard.to_1D_array();

    auto shm_ptr = ic.open_shm("/scoreboard", scores_size * sizeof(long) );

    auto sem = ic.open_sem("test", 0);

    if (fork() == 0) {

        sem_wait(sem);
        cout << "\nstart fork\n";
                              cout.flush();
        printArray(static_cast<long *>(shm_ptr), scores_size/100, 20);

        sem_post(sem);
        exit(0);
    }

    cout << "Counting" << endl;
    for (int i = 0; i < scores_size; ++i) {
        static_cast<long *>(shm_ptr)[i] = i;
    }
    cout << "Data ready";
    cout.flush();



cout << "----------------------\n";

    cout << "Wiping" << endl;
    for (int i = 0; i < scores_size; ++i) {
        static_cast<long *>(shm_ptr)[i] = 0;
    }


    //Closing shared memory
    ic.close_shm(shm_ptr);
    cout.flush();


    mq_attr attr{};
    attr.mq_flags = 0;
    attr.mq_maxmsg = 10;
    attr.mq_msgsize = sizeof(NewDataTypes::Msg2Judge);
    attr.mq_curmsgs = 0;
    constexpr auto judges_line_name = "/judgesLine";
    const auto judges_line = mq_open(judges_line_name, O_CREAT | O_RDWR, 0600, &attr);
    if (judges_line == -1) {
        cerr << errno << endl;
        perror("mq_open");
        exit(1);
    }

    if (const int pid = fork(); pid == 0) {
        judge::run(judges_line, 1);
    } else if (pid == -1) {
        cerr << errno << endl;
        perror("fork");
        exit(1);
    }

    // Create the message with proper type
    NewDataTypes::Msg2Judge msg;// Set message type
    msg.NN1_id = 1;
    msg.NN1 = NewDataTypes::NeuralNetwork(5,3);
    msg.NN2_id = 2;
    msg.NN2 = NewDataTypes::NeuralNetwork(6,4);
    msg.rounds_limit = stoi(RUN_PROPERTIES["rounds-limit"]);


    if ( mq_send(judges_line,reinterpret_cast<const char *>(&msg),sizeof(msg),1) == -1) {
        cout << errno;
        exit(1);
    }
    sleep(1);
    cout << endl << "--------------------------------------\n" << msg.to_string() << endl << "--------------------------------------\n";

    mq_close(judges_line);
    mq_unlink(judges_line_name);

}