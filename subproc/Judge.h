//
// Created by Elmo on 12/1/26.
//
#pragma once

#include <semaphore.h>
#include <mqueue.h>
#include <set>
#include <sys/wait.h>

#include "Prisoner.h"
#include "../misc/NewDataTypes.h"
#include "../misc/Generators.h"
#include "../misc/Intercoms.h"


using namespace std;

template<typename T>
std::pair<T,T> operator+( std::pair<T,T> L, std::pair<T,T> R) {

    return {L.first + R.first, L.second + R.second};
}

inline void print_sem_value(sem_t* sem, const std::string &sem_name = "") {
    int v = -1;
    sem_getvalue(sem, &v);
    if (v == -1) perror("print_sem_value (sem_getvalue)");
    else{
        if (sem_name.empty())
            cout << "Semaphore " << sem << " value: " << v << endl;
        else
            cout << "Semaphore " << sem_name << " value: " << v << endl;
    }
}
namespace judge {

    /* < PID, pipe_in, pipe_out >
     *
     * pipe_in
     * judge -> | snd_in ------- rcv_in | -> prisoner
     *
     * pipe_out
     * judge <- | rcv_out ----- snd_out | <- prisoner
    */
    [[nodiscard]] static int launch_prisoner(const NewDataTypes::PrisonerBundle &pb) {
        // Prisoner start
        const auto pid = fork();
        switch ( pid) {
            case 0:
                //cout << "KID > " << getpid() << " < "<< std::endl;
                cout.flush();
                prisoner::run(pb);
                //cout << "KID > " << getpid() << " < EXIT"<< std::endl;
                exit(0);
            case -1:
                // Fork() error handling
                perror("fork");
                cerr << "Unable to create prisoners process" << endl;
                kill(0, SIGTERM);
                exit(errno);
            default:
                break;
        }

        return pid;
    }

    inline struct backup_pointers {
        sem_t * run_game_sem;
        sem_t * p1_sem;
        sem_t * p2_sem;

        int p1p;
        int p2p;

        Generators * gen;
        Intercoms * ic;
    } BP = {};

    inline void ERROR_HANDLER(const int signal) {
        std::cerr << "SIGNAL " << signal << " IN JUDGE " << getpid() << std::endl;

        kill(0, signal);
        wait(nullptr);
        wait(nullptr);

        sem_wait(BP.run_game_sem);
        //print_sem_value(run_game_sem, "run_game_sem");

        //print_sem_value(p1_sem, "p1_sem");
        sem_post(BP.p1_sem);
        //print_sem_value(p1_sem, "p1_sem");

        //print_sem_value(p2_sem, "p2_sem");
        sem_post(BP.p2_sem);
        //print_sem_value(p2_sem, "p2_sem");
        close(BP.p1p);
        close(BP.p2p);
        wait(nullptr);
        wait(nullptr);
        //sleep(1);
        BP.gen->~Generators();
        BP.ic->~Intercoms();
        exit(signal);
    }

    static void run(const mqd_t judges_line, long *scoreboard_ptr, sem_t* sb_sem, const int NN_in_run, const std::pair<int,int>* payouts, const vector<NewDataTypes::NeuralNetwork> &NN_collection ) {

        // Setup signal handler
        struct sigaction sa {};
        sa.sa_handler = on_stop;
        for (const int s : {SIGINT, SIGTERM, SIGHUP}) sigaction(s, &sa, nullptr);
        signal(SIGPIPE, SIG_IGN);

        // Receive a message
        NewDataTypes::Msg2Judge msg{};
        uint msg_priority;
        mq_receive(judges_line, reinterpret_cast<char *>(&msg),sizeof(msg),&msg_priority);

        const auto &NN1 = NN_collection[msg.NN1_id];
        const auto &NN2 = NN_collection[msg.NN2_id];


        //cout << "Judge pid: " << getpid() << " started\nReceived: " << msg.to_string() <<endl;
        //std::cout << "Input weights 1\n";
        //NN1.in2hidden_weights.weights.print();

        //std::cout << "Hidden weights 1\n";
        //NN1.hidden2out_weights.weights.print();


        //std::cout << "Input weights 2\n";
        //NN2.in2hidden_weights.weights.print();

        //std::cout << "Hidden weights 2\n";
        //NN2.hidden2out_weights.weights.print();


        // Prepare IPC
        int ERR_CODE = 0;
        Generators gen{};
        Intercoms ic{};

        // Get unique Judge name
        const std::string name = gen.get_rand_string(8);
        // Semaphores
        auto run_game_sem = ic.open_sem((name+"_game").c_str(),1);
        auto p1_sem = ic.open_sem((name+"_p1_round").c_str(),0);
        auto p2_sem = ic.open_sem((name+"_p2_round").c_str(),0);
        auto response_ready_sem = ic.open_sem((name+"_response_ready").c_str(),0);
        auto p1_response_flag_sem = ic.open_sem((name+"_p1_response_flag").c_str(),0);
        auto p2_response_flag_sem = ic.open_sem((name+"_p2_response_flag").c_str(),0);

        //cout << "Semaphores ready\n" ;

        std::pair<int, int> scores = {0,0};
        //cout << "Scores ready\n" ;
        std::pair<int, int> responses = {false,false};
        //cout << "Responses ready\n" ;
        std::pair<int, int> last_round_result = {0,0};
        //cout << "Rounds ready\n" ;


        // Pipes
        auto p1_pipe = "/dev/shm/"+ name + "_p1_pipe";
        ic.mkpipe(p1_pipe.c_str());
        //cout << "Pipe1 ready\n" ;
        auto p2_pipe = ("/dev/shm/"+name + "_p2_pipe");
        ic.mkpipe(p2_pipe.c_str());
        //cout << "Pipe2 ready\n" ;


        // Preparing prisoners bundles
        NewDataTypes::PrisonerBundle pb1{
            .NN = NN1,
            .run_game_sem = run_game_sem,
            .start_game_sem = p1_sem,
            .response_ready = response_ready_sem,
            .response_flag = p1_response_flag_sem,
            .pipe_name = p1_pipe.c_str()
            };
        //cout << "Bundle1 ready\n" ;
        //pb1.print();

        NewDataTypes::PrisonerBundle pb2{
            .NN = NN2,
            .run_game_sem = run_game_sem,
            .start_game_sem = p2_sem,
            .response_ready = response_ready_sem,
            .response_flag = p2_response_flag_sem,
            .pipe_name = p2_pipe.c_str()
            };

        //pb2.print();
        //cout << "Bundle2 ready\n" ;

        // Launching prisoners
        int p1_pid = launch_prisoner(pb1);
        int p1_status = -1;
        int p2_pid = launch_prisoner(pb2);
        int p2_status = -1;
        //cout << "Prisoners ready\n";



        // Test if prisoners successfully launched
        if (Intercoms::timed_wait_sem(response_ready_sem, 10) == -1 ||
            Intercoms::timed_wait_sem(response_ready_sem, 10) == -1) {
            if (errno == ETIMEDOUT) {
                std::cerr << "Timed-out prisoner startup time" << std::endl;
            }else {
                perror("Judge::run (Intercoms::timed_wait_sem)");
            }
            exit(408);
        }

        // Game run sections
        int p1p = open(p1_pipe.c_str(), O_WRONLY);
        if (p1p < 0) {
            std::cerr << "Error opening pipe " << p1_pipe << std::endl;
            perror("open");
            exit(errno);
        }
        //cout << "Pipe1 ready\n";

        int p2p = open(p2_pipe.c_str(), O_WRONLY);
        if (p2p < 0) {
            std::cerr << "Error opening pipe " << p2_pipe << std::endl;
            perror("open");
            exit(errno);
        }
        //cout << "Pipe2 ready\n";

        BP = {
            .run_game_sem = run_game_sem,
            .p1_sem = p1_sem,
            .p2_sem = p2_sem,
            .p1p = p1p,
            .p2p = p2p,
            .gen = &gen,
            .ic = &ic
        };

        for ( int R = 0 ; R < msg.rounds_limit ; ++R) {
            if (STOP) { ERR_CODE = 1; goto judges_end; }

            pid_t r1 = waitpid(p1_pid, &p1_status, WNOHANG);
            pid_t r2 = waitpid(p2_pid, &p2_status, WNOHANG);

            if (r1 < 0) std::perror("waitpid p1");
            if (r2 < 0) std::perror("waitpid p2");


            if (r1 > 0 || r2 > 0) {
                if (r1 > 0) {
                    ERR_CODE = p1_status;
                }
                if (r2 > 0) {
                    ERR_CODE = p2_status;
                }
                std::cerr << "Canceling game ( pid: " <<getpid() << ") " << p1_pid << " vs "<< p2_pid << " -> code: " << ERR_CODE << std::endl;

                goto judges_end;
            }


            // Sending data to Prisoners
            int value = last_round_result.first + msg.zero_offset;
            if (write(p1p, &value, sizeof(value)) != sizeof(value)) {
                perror("write");
            }
            //cout << "Packet1 sent\n" << value << endl;
            value = last_round_result.second + msg.zero_offset;
            if (write(p2p, &value, sizeof(value)) != sizeof(value)) {
                perror("write");
            }
            //cout << "Packet2 sent\n" << value << endl;

            // Informing Prisoners that they can start counting
            sem_post(p1_sem);
            sem_post(p2_sem);

            // Double wait for response
            Intercoms::timed_wait_sem(response_ready_sem);
            Intercoms::timed_wait_sem(response_ready_sem);


            if (sem_getvalue(p1_response_flag_sem, &responses.first) == -1 ||
                sem_getvalue(p2_response_flag_sem, &responses.second) == -1) {
                cerr << "Error occurred in response flag reading. Canceling this game..." << endl;
                ERR_CODE = 403;
                goto judges_end;
            }

            // Prise distribution
            // 0 - defect
            // 1 - cooperate
            if (responses == pair<int,int>{0,0}) {
                last_round_result = payouts[2];
            }
            else if (responses == pair<int,int>{0,1}) {
                last_round_result = payouts[1];
            }
            else if (responses == pair<int,int>{1,0}) {
                last_round_result.first = payouts[1].second;
                last_round_result.second = payouts[1].first;
            }else if (responses == pair<int,int>{1,1}) {
                last_round_result = payouts[0];
            }

            scores.first += last_round_result.first;
            scores.second += last_round_result.second;
            //cout << "NEXT " << scores.first << ',' << scores.second << endl;
            sleep(5);
        }


        // Debug sleep for watching ipcs.
        // sleep(1);

        sem_wait(sb_sem);

        //cout << " Game finished: < " << msg.NN1_id << " , " << msg.NN2_id << " >" << " :: < " << scores.first << " , " << scores.second << " >" << endl;
        scoreboard_ptr[msg.NN1_id * NN_in_run + msg.NN2_id] = scores.first  ;
        if (msg.NN1_id != msg.NN2_id)
            scoreboard_ptr[msg.NN2_id * NN_in_run + msg.NN1_id] = scores.second ;

        sem_post(sb_sem);
        //slowLog("Scores went");


        // Ending Judge process
    judges_end:

        //print_sem_value(run_game_sem, "run_game_sem");
        sem_wait(run_game_sem);
        //print_sem_value(run_game_sem, "run_game_sem");

        //print_sem_value(p1_sem, "p1_sem");
        sem_post(p1_sem);
        //print_sem_value(p1_sem, "p1_sem");

        //print_sem_value(p2_sem, "p2_sem");
        sem_post(p2_sem);
        //print_sem_value(p2_sem, "p2_sem");
        close(p1p);
        close(p2p);
        wait(nullptr);
        wait(nullptr);
        //sleep(1);
        gen.~Generators();
        ic.~Intercoms();
        //cerr << "Judge " << getpid() << " completed with code " << ERR_CODE << endl;
        exit(ERR_CODE);

    }
}

