//
// Created by Elmo on 23/11/2026.
//

#pragma once
#include <random>

#include "./Array2D.h"


class Generators {
    std::mt19937 GEN;

public:
    Generators() {
        GEN = std::mt19937(std::random_device{}());
    }
    Generators(const long seed) {
        GEN = std::mt19937(seed);
    }

    template<typename T = double>
    void fill_2D_array(Array2D<T>& arr, T min, T max, int height = -1, int width = -1 ) {
        width = width == -1 ? arr.width : width;
        height = height == -1 ? arr.height : height;

        for (int h=0; h<height; h++) {
            for (int w=0; w<width; w++) {
                arr.set(h, w, get_rand_real<T>(min, max) );
            }
        }
    }

    template<typename T = int>
    void fill_2D_array_int( Array2D<T>& arr, T min, T max, int width = -1, int height = -1) {
        width = width == -1 ? arr.width : width;
        height = height == -1 ? arr.height : height;

        for (int h=0; h<height; h++) {
            for (int w=0; w<width; w++) {
                arr.set(h, w, get_rand_int<T>(min, max) );
            }
        }
    }


    template<typename T>
    T get_rand_real(T min, T max) {
        std::uniform_real_distribution<T> rand(min, max);

        return rand(GEN);
    }

    template<typename T>
    T get_rand_int(T min, T max) {
        std::uniform_int_distribution<T> rand(min, max);
        return rand(GEN);
    }

    std::string get_rand_string(const int length,
                                const std::vector<char>& chars = {'0','1','2','3','4','5','6','7','8','9',
                                                           'A','B','C','D','E','F','G','H','I','J','K','L','M',
                                                           'N','O','P','Q','R','S','T','U','V','W','X','Y','Z',
                                                           'a','b','c','d','e','f','g','h','i','j','k','l','m',
                                                           'n','o','p','q','r','s','t','u','v','w','x','y','z'}
        ) {
        std::string txt;
        for (int i = 0; i < length; ++i) {
            const auto num = get_rand_int<unsigned long>(0, chars.size()-1);
            txt += chars[num];
        }
        return txt;
    }
};
