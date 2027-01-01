# pragma once
#include <algorithm>
#include <numeric>
#include <string>
#include <vector>

#include "../misc/Array2D.h"


using namespace std;


static double round(const double val, const int precision) {
    return static_cast<double>( static_cast<int>(val * pow(10, precision)) ) / pow(10, precision);
}

inline void cls() {
    cout<< "\x1b[2J\x1b[H";
    //system("clear");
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
    static auto gen_start_time = chrono::steady_clock::now();
    static auto sim_start_time = chrono::steady_clock::now();

    static void log_scores( sem_t * sb_sem, long * SHM_SCOREBOARD_ARR, const int NN_in_games,
        const int done_games, const int total_games, const int current_gen, const int total_gen,
        const int rounds_per_game) {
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
        unsigned int leaderboard_index = 30;

        // Setting up header
        string txt = "Leaderboard ";
        if (leaderboard_index > NN_in_games) {
            leaderboard_index = NN_in_games;
        }else {
            txt += "(top " + to_string(leaderboard_index) + ")";
        }

        txt += ": \t\t Progress: " + to_string(done_games) + " / " + to_string(total_games) + " ( "
            + to_string( static_cast<double>(done_games)/static_cast<double>(total_games) * 100 ).substr(0,5) + "% )";

        txt += "\t\tGeneration: "+ to_string(current_gen) + " / " + to_string(total_gen)
            +" ( " +to_string( static_cast<double>(current_gen)/static_cast<double>(total_gen) * 100 ).substr(0,4) + "% )\n";

        // Setting up scoreboard
        auto max_id = 0;
        for (int i = 0; i < leaderboard_index; i++) {
            max_id = max(max_id, (leaderboard[i].first));
        }

        for (unsigned int i = 0; i < leaderboard_index; i++ ) {
            for (int j = 0; j < static_cast<int>(log10(leaderboard_index)) - static_cast<int>(log10(i+1)); j++) {
                txt += ' ';
            }
            txt += to_string(i+1) + ": ID " + to_string(leaderboard[i].first);
            for (int j = 0; j < static_cast<int>(log10(max_id)) - static_cast<int>(log10( max(leaderboard[i].first,1))); j++) {
                txt += ' ';
            }
            txt += " > ";
            if (max_score > 0) {
                constexpr int line_len = 100;
                const int repeats = static_cast<int>(static_cast<double>(leaderboard[i].second) / static_cast<double>(max_score) * line_len);
                for (int c = 0; c <= repeats; c++) {
                    txt += '>';
                }
            }
            txt += " " + to_string(leaderboard[i].second) + "\n";
        }

        // Adding run duration
        const auto t_now = chrono::steady_clock::now().time_since_epoch().count();
        auto gen_start = gen_start_time.time_since_epoch().count();
        const auto sim_start = sim_start_time.time_since_epoch().count();
        auto duration = t_now - gen_start;
        auto duration_ms = duration/1000/1000;
        long double duration_sec = static_cast<long double>(duration_ms)/1000.0;
        txt += "Generation time: " + to_string( duration_sec ).substr(0,static_cast<int>(log10(duration_ms) + 3)) + "s\t\t";

        // Adding generation statistics
        auto games_per_sec = static_cast<double>(done_games)/duration_sec;
        txt += to_string(games_per_sec).substr(0,static_cast<int>(log10(games_per_sec) + 3) ) + " games/s ( " + to_string(rounds_per_game) + " round per game)\t\t";

        auto eta = total_games/games_per_sec - duration_sec;
        txt += "ETA: " + to_string(static_cast<int>(eta)) + "s\n";

        // Adding simulations stats
        duration = t_now - sim_start;
        duration_ms = duration/1000/1000;
        duration_sec = static_cast<long double>(duration_ms)/1000.0;
        txt += "Simulation time: " + to_string( duration_sec ).substr(0,static_cast<int>(log10(duration_ms) + 3)) + "s\t\t";

        games_per_sec = static_cast<double>(done_games + total_games*(current_gen-1))/duration_sec;
        txt += to_string(games_per_sec).substr(0,static_cast<int>(log10(games_per_sec) + 3) ) + " games/s\t\t";


        eta = total_games*(total_gen)/games_per_sec - duration_sec;
        txt += "ETA: " + to_string(static_cast<int>(eta)) + "s\n";

        cout << txt << endl;
        txt.clear();
        cout.flush();
    }

};
