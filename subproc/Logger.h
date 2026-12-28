# pragma once
#include <algorithm>
#include <numeric>
#include <string>
#include <vector>

#include "../misc/Array2D.h"


using namespace std;

inline void cls() {
    // cout<< "\x1b[2J\x1b[H";
    system("clear");
}

inline vector<string> split(string txt, const string& str) {
    auto n = txt.find_first_of(str);
    vector<string> result;

    while (n != string::npos) {
        result.push_back(txt.substr(0, n));
        txt.erase(0, n+1);
        n = txt.find_first_of(str);
    }
    result.push_back(txt);
    return result;
}



namespace logger {
    inline void log( const string& str, const string& color = "\033[32m") {
        cout << color << str << "\033[0m" << endl;
    }

    inline void SIGNAL_HANDLER(const int signal) {
        STOP = signal;
    }

    static void log_scores( sem_t * sb_sem, long * SHM_SCOREBOARD_ARR, const int NN_in_games
        , const int done_games, const int total_games) {


            Array2D<long> SCOREBOARD(NN_in_games, NN_in_games);
            vector<pair<int, long>> leaderboard;
            long max_score = 0;

            // Creating snapshot of scoreboard for processing
            sem_wait(sb_sem);
            SCOREBOARD.import_from_1D_array(SHM_SCOREBOARD_ARR, NN_in_games*NN_in_games);
            sem_post(sb_sem);

            for (int i = 0; i < NN_in_games; i++) {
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

            // Printing section
            cls();


            cout << "Leaderboard (top 30): \t\t\t Progress: " << done_games << " / "<< total_games << endl;
            for ( int i = 0; i < 30; i++ ) {
                cout << i+1 << ": ID " << leaderboard[i].first  << " > ";
                if (max_score > 0) {
                    constexpr int line_len = 100;
                    const int repeats = static_cast<int>(static_cast<double>(leaderboard[i].second) / static_cast<double>(max_score) * line_len);
                    for (int c = 0; c <= repeats; c++) {
                        cout << '#';
                    }
                }
                cout<< " " << leaderboard[i].second << endl;
            }


        }

};