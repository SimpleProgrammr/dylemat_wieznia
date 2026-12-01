#include <iostream>
#include <random>
#include <algorithm>
#include <signal.h>
#include <fstream>
#include <semaphore.h>
#include <unistd.h>

#include "misc/Array2D.h"
#include "misc/Generators.h"
#include "misc/SignalHandlers.h"

using namespace std;

static int PRISONERS_LIMIT;
static int GENERATIONS_LIMIT;
static int JUDGES_LIMIT;
static int SEM_TIMEOUT;
static std::pair<int,int> PAYOUT_TABLE[3];

static void setup_interface() {

    cout << "Hi, this is training facility for prisoners.\nWe train them to solve prisoners dilemma.\nSquid Game style :)\n\n ";

    prisoners:
        cout << "Enter max prisoners count (must be divisible by 2 and greater that 0): ";
    if (cin >> PRISONERS_LIMIT) {
        if (PRISONERS_LIMIT % 2 !=0  || PRISONERS_LIMIT <= 0) {
            cout << endl << PRISONERS_LIMIT << " is not a multiple of 2 on is not greater than 0\n";
            goto prisoners;
        }
    }else {
        cin.clear();
        cin.ignore();
        cout << endl << "Invalid character\n";
        goto prisoners;
    }

    judges:
            cout << "Enter max simultaneous games count (must be greater that 0): ";
    if (cin >> JUDGES_LIMIT) {
        if (JUDGES_LIMIT % 2 !=0  || JUDGES_LIMIT <= 0) {
            cout << endl << JUDGES_LIMIT << " is not a multiple of 2 on is not greater than 0\n";
            goto judges;
        }
    }else {
        cin.clear();
        cin.ignore();
        cout << endl << "Invalid character\n";
        goto judges;
    }

    generations:
        cout << "Enter max generations count: ";
    if (cin >> GENERATIONS_LIMIT){
        if (GENERATIONS_LIMIT <= 0) {
            cout << endl << "Generations limit must be greater than 0\n";
            goto generations;
        }
    }else {
        cin.clear();
        cin.ignore();
        cout << endl << "Invalid character\n";
        goto generations;
    }


    string response;
    weights:
        cout << "Do you want to load starting weights from \'./weights.nn\' file? ( Yy / Nn ): ";
    if (cin >> response && !response.empty()) {
        if (static_cast<char>(tolower(response[0])) == 'y') {
            //TODO: load weights from file
        } else if (static_cast<char>(tolower(response[0])) == 'n') {
            //TODO: generate weights
        }
        else
            goto weights;
    }else {
        cin.clear();
        cin.ignore();
        cout << endl << "Invalid character\n";
        goto weights;
    }
}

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

    cout << "Payout Table" << endl;
    cout << "           | Cooperate |   Defect  \n";
    cout << "-----------------------------------\n";
    cout << " Cooperate |    " << PAYOUT_TABLE[0].first << ',' << PAYOUT_TABLE[0].second << "    |    " << PAYOUT_TABLE[1].second << ',' << PAYOUT_TABLE[1].first<<"    \n";
    cout << "-----------------------------------\n";
    cout << "   Defect  |    " << PAYOUT_TABLE[1].first << ',' << PAYOUT_TABLE[1].second << "    |    " << PAYOUT_TABLE[2].first << ',' << PAYOUT_TABLE[2].second<<"    \n" ;
}

static void set_errors_handlers() {
    SignalHandlers::setup(SIGQUIT, sigquit_handler);

}

int main() {

    set_errors_handlers();

    read_payout_table();



}