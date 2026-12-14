//
// Created by Elmo on 12/1/26.
//
#pragma once
#include <semaphore.h>
#include <mqueue.h>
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

namespace judge {

    /* < PID, pipe_in, pipe_out >
     *
     * pipe_in
     * judge -> | snd_in ------- rcv_in | -> prisoner
     *
     * pipe_out
     * judge <- | rcv_out ----- snd_out | <- prisoner
    */
    static tuple<int, int, int> launch_prisoner(Intercoms &ic, NewDataTypes::NeuralNetwork &NN) {
        // Prisoner start
        auto [ snd_in, rcv_in ] = ic.open_pipe();
        auto [ snd_out, rcv_out ] = ic.open_pipe();

        const auto pid = fork();
        switch ( pid) {
            case 0:
                close(snd_in);
                cout << " > " << getpid() << " < "<< std::endl;
                cout.flush();
                prisoner::run(NN, rcv_in, snd_out );
                exit(0);
            case -1:
                // Fork() error handling
                perror("fork");
                cerr << "Unable to create prisoners process" << endl;
                kill(0, SIGTERM);
                exit(errno);
            default:
                close(rcv_in);
                close(snd_out);
                break;
        }

        return {pid, snd_in, rcv_out};
    }

    static void run(const mqd_t judges_line, long *scoreboard_ptr, sem_t* sb_sem, const int NN_in_run, std::pair<int,int>* payouts ) {
        NewDataTypes::Msg2Judge msg{};
        uint msg_priority;
        mq_receive(judges_line, reinterpret_cast<char *>(&msg),sizeof(msg),&msg_priority);

        Generators gen{};
        Intercoms ic{};

        // Prisoners - start
        auto [p1_pid, p1_snd, p1_out] = launch_prisoner(ic,msg.NN1);
        int p1_status = 0;

        auto [p2_pid, p2_snd, p2_out] = launch_prisoner(ic,msg.NN2);
        int p2_status = 0;


        pair<int,int> last_round_result = {0,0};
        pair<int,int> scores = {0,0};
        pair<bool,bool> responses = {false,false};

        int rounds_to_go = msg.rounds_limit;
        while (
            waitpid(p1_pid, &p1_status, WNOHANG) == 0 &&
            waitpid(p2_pid, &p2_status, WNOHANG) == 0 &&
            rounds_to_go > 0
            ) {
            cout << getpid() << " SEND\n";
            char c1 = '0' + last_round_result.first;
            char c2 = '0' + last_round_result.second;
            write(p1_snd, &c1, sizeof(char));
            write(p2_snd, &c2, sizeof(char));


            read(p1_snd, &responses.first, sizeof(bool));
            read(p2_snd, &responses.second, sizeof(bool));
            cout << getpid() << " RCV: (" << responses.first << ", "<< responses.second << ")\n";
            cout << " > " << getpid() << " < ( " << rounds_to_go << " ) | " << responses.first << " : " << responses.second << std::endl;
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


            rounds_to_go--;
            }

        if (p1_status ==-1 || p2_status == -1) {
            cerr << "Process " << p1_pid << " or " << p2_pid << " encountered an error. This game is canceled and is going to be retried";
            exit(-1);
        }
        kill(p1_pid, SIGTERM);
        kill(p2_pid, SIGTERM);

        int res = 0;
        while(wait(&res)>0) {
            if (res != 0) {
                cerr << "Something wrong I can feel it... " << res << endl;
                exit(res);
            }
        }


        sem_wait(sb_sem);

        cout << "< " << msg.NN1_id << " , " << msg.NN2_id << " >" << endl;
        scoreboard_ptr[msg.NN1_id * NN_in_run + msg.NN2_id] = scores.first  ;
        if (msg.NN1_id != msg.NN2_id)
            scoreboard_ptr[msg.NN2_id * NN_in_run + msg.NN1_id] = scores.second ;

        sem_post(sb_sem);


        cout.flush();
        exit(0);
    }

}

