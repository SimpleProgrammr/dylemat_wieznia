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
#include "opensource-lib/cpp-properties/PropertiesParser.h"

using namespace std;

static pmr::map<string, string> RUN_PROPERTIES= {
    {"max-prisoners-processes","100"},
    {"rounds-limit","200"},
    {"rounds-min","100"},
    {"round-timeout","100"},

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



}