//
// Created by Elmo on 12/1/26.
//
#pragma once
#include <iomanip>
#include <semaphore.h>
#include <mqueue.h>
#include <sys/wait.h>

#include "Prisoner.h"
#include "../misc/NewDataTypes.h"
#include "../misc/Generators.h"
#include "../misc/Intercoms.h"
#include "../misc/NewDataTypes.h"


using namespace std;

template<typename T>
std::pair<T,T> operator+( std::pair<T,T> L, std::pair<T,T> R) {

    return {L.first + R.first, L.second + R.second};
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
    static int launch_prisoner(NewDataTypes::PrisonerBundle &pb) {
        // Prisoner start
        const auto pid = fork();
        switch ( pid) {
            case 0:

                cout << "KID > " << getpid() << " < "<< std::endl;
                cout.flush();
                prisoner::run(pb );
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

    static void run(const mqd_t judges_line, long *scoreboard_ptr, sem_t* sb_sem, const int NN_in_run, const std::pair<int,int>* payouts ) {
        // Receive a message
        NewDataTypes::Msg2Judge msg{};
        uint msg_priority;
        mq_receive(judges_line, reinterpret_cast<char *>(&msg),sizeof(msg),&msg_priority);
        cout << "Judge pid: " << getpid() << " started\nReceived: " <<  msg.to_string() << endl;



        // Prepare IPC
        Generators gen{};
        Intercoms ic{};
        // Get unique Judge name
        std::string name = gen.get_rand_string(8);
        // Semaphores
        auto run_game_sem = ic.open_sem((name+"_game_sem").c_str(),1);
        auto p1_sem = ic.open_sem((name+"_p1_round_sem").c_str(),0);
        auto p2_sem = ic.open_sem((name+"_p2_round_sem").c_str(),0);
        auto ready_response_sem = ic.open_sem((name+"_response_sem").c_str(),0);
        // Pipes
        auto p1_pipe = "/dev/shm/"+ name + "_p1_pipe";
        ic.mkpipe(p1_pipe.c_str());
        auto p2_pipe = ("/dev/shm/"+name + "_p2_pipe");
        ic.mkpipe(p2_pipe.c_str());
        auto response_pipe = ("/dev/shm/"+name + "_response_pipe"); ic.mkpipe(response_pipe.c_str());

        // TODO : LAUNCH prisoners

        for ( int R = 0 ; R < msg.rounds_limit; ++R) {
            //
            //
            //TODO: Prisoners comms
            //
            //
        }

        sleep(1);
        gen.~Generators();
        ic.~Intercoms();
        exit(0);
        return;


        const auto game_run_sem = ic.open_sem(("game-sem-"+gen.get_rand_string(6)).c_str(),1);

        // Prisoners - start
        const string p1_name = gen.get_rand_string(6);
        auto p1_bundle = NewDataTypes::PrisonerBundle{.NN = msg.NN1};
        p1_bundle.in_use_sem = ic.open_sem(p1_name.c_str(), 0);
        p1_bundle.game_sem = game_run_sem;
        p1_bundle.board = static_cast<int *>(ic.open_shm(p1_name.c_str(), sizeof(int)*2));
        const auto p1_pid = launch_prisoner(p1_bundle);
        int p1_status =0;

        const string p2_name = gen.get_rand_string(6);
        auto p2_bundle = NewDataTypes::PrisonerBundle{.NN = msg.NN1};
        p2_bundle.in_use_sem = ic.open_sem(p2_name.c_str(), 0);
        p2_bundle.game_sem = game_run_sem;
        p2_bundle.board = static_cast<int *>(ic.open_shm(p2_name.c_str(), sizeof(int)*2));
        const auto p2_pid= launch_prisoner(p2_bundle);
        int p2_status =0;

        cout << "Bundles ready > " << getpid() << "\t-\tRound to go: "<< msg.rounds_limit << endl;
        cout.flush();

        pair<int,int> last_round_result = {0,0};
        pair<int,int> scores = {0,0};
        pair<bool,bool> responses = {false,false};

        int rounds_to_go = msg.rounds_limit;
        bool err = false;

        while (
            waitpid(p1_pid, &p1_status, WNOHANG) == 0 &&
            waitpid(p2_pid, &p2_status, WNOHANG) == 0 &&
            rounds_to_go > 0
            ) {
            cout.flush();
            // Starting a round

            // Configuring max timeout
            timespec max_wait{};
            clock_gettime(CLOCK_REALTIME, &max_wait);
            max_wait.tv_sec += 5;


            // Running a round (sending status)
            cout << getpid() << " SENDING\n";
            p1_bundle.board[0] = last_round_result.first;
            p2_bundle.board[0] = last_round_result.second;

            p1_bundle.board[1] = -1;
            p2_bundle.board[1] = -1;
            cout.flush();
            sem_post(p1_bundle.in_use_sem);
            sem_post(p2_bundle.in_use_sem);


            // Awaiting response
            auto wait_p1 = std::thread([&]() {
                if (sem_timedwait(p1_bundle.in_use_sem, &max_wait) == -1) {
                    err = true;
                }
            });
            auto wait_p2 = std::thread([&]() {
                if (sem_timedwait(p2_bundle.in_use_sem, &max_wait) == -1) {
                    err = true;
                }
            });


            wait_p1.join();
            wait_p2.join();
            if (err) {
                cerr << "Round " << getpid() <<" interrupted. Exiting...";
                break;
            }



            if (p1_bundle.board[1] == -1 || p2_bundle.board[1] == -1) {
                sem_post(p1_bundle.in_use_sem);
                sem_post(p2_bundle.in_use_sem);
                if (p1_bundle.board[1] == p2_bundle.board[1]) {
                    cerr << "Miss-step\n";
                    continue;
                }
                cerr << "Error in calculations\n";
                err = true;
                break;
            }

            // Reading response
            cout << getpid() << " RECEIVING\n";
            responses.first = p1_bundle.board[1];
            responses.second = p2_bundle.board[1];


            cout << " > " << getpid() << " < ( " << rounds_to_go << " ) RCV: " << responses.first << " : " << responses.second << std::endl;
            cout.flush();
            // 0 - defect
            // 1 - cooperate
            if (responses == pair<bool,bool>{0,0}) {
                last_round_result = payouts[2];
            }
            else if (responses == pair<bool,bool>{0,1}) {
                last_round_result = payouts[1];
            }
            else if (responses == pair<bool,bool>{1,0}) {
                last_round_result.first = payouts[1].second;
                last_round_result.second = payouts[1].first;
            }else if (responses == pair<bool,bool>{1,1}) {
                last_round_result = payouts[0];
            }
            scores = scores + last_round_result;
            cout << "Scores at " << getpid() << ": " << scores.first << " , " << scores.second << endl;
            sleep(2);
            rounds_to_go--;

            }

        if (p1_status ==-1 || p2_status == -1) {
            cerr << "Process " << p1_pid << " or " << p2_pid << " encountered an error. This game is canceled and is going to be retried.";
            exit(-1);
        }

        //slowLog("Ending prisoners");

        sem_wait(game_run_sem);
        sem_post(p1_bundle.in_use_sem);
        sem_post(p2_bundle.in_use_sem);


        int res = 0;
        while(wait(&res)>0) {
            if (res != 0) {
                cerr << "Something wrong I can feel it... " << res << endl;
                exit(res);
            }
        }


        // Submitting score
        if (!err) {
            //slowLog("Submitting scores");

            sem_wait(sb_sem);

            cout << " Game finished: < " << msg.NN1_id << " , " << msg.NN2_id << " >" << " :: < " << scores.first << " , " << scores.second << " >" << endl;
            scoreboard_ptr[msg.NN1_id * NN_in_run + msg.NN2_id] = scores.first  ;
            if (msg.NN1_id != msg.NN2_id)
                scoreboard_ptr[msg.NN2_id * NN_in_run + msg.NN1_id] = scores.second ;

            sem_post(sb_sem);
            //slowLog("Scores went");


        }
        ic.~Intercoms();
        exit(0);

    }
}

