#pragma once
#include <cmath>
#include <algorithm>

struct AnimValue {
    float current;
    float target;
    float speed;

    AnimValue(float v = 0.0f, float s = 6.0f) : current(v), target(v), speed(s) {}

    void SetTarget(float t) { target = t; }

    void Update(float dt) {
        float diff = target - current;
        if (fabsf(diff) < 0.0005f)
            current = target;
        else
            current += diff * std::min(1.0f, speed * dt);
    }
};
