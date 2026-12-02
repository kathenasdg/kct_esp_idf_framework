///
/// @file colorworks_animation.c
///
/// @brief Generate colourful rocket flights and radial bursts by time.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include "colorworks_animation.h"

#include <stddef.h>
#include <string.h>

// These fixed-point directions surround the explosion in twenty sectors.
// A value of 1024 represents one pixel of distance per radius pixel.
static const int16_t spark_x[KCT_COLORWORKS_SPARKS] = {
    1024, 828, 602, 316, 0, -316, -602, -974,
    -1024, -828, -602, -316, 0, 316, 602, 974
};
static const int16_t spark_y[KCT_COLORWORKS_SPARKS] = {
    0, 602, 828, 974, 1024, 974, 828, 316,
    0, -602, -828, -974, -1024, -974, -828, -316
};

/// @brief Cheap, repeatable randomness without a platform RNG dependency.
static uint32_t next_random(kct_colorworks_animation *scene)
{
    uint32_t number = scene->random_state;
    number ^= number << 11;
    number ^= number >> 16;
    number ^= number << 5;
    scene->random_state = number;

    return number;
}

/// @brief Keep rocket targets and centres inside the visible display.
static int32_t clamp_position(int32_t value, int32_t min, int32_t max)
{
    if(value < min) {
        return min;
    }

    return value > max ? max : value;
}

bool kct_colorworks_animation_initialize(kct_colorworks_animation *scene,
    int32_t width, int32_t height, int64_t now_milliseconds)
{
    if(scene == NULL || width < 240 || height < 180) {
        return false;
    }

    memset(scene, 0, sizeof(*scene));
    scene->width = width;
    scene->height = height;
    scene->next_salvo_milliseconds = now_milliseconds;
    scene->random_state = 0xAD53C71Bu;
    scene->initialised = true;

    return true;
}

bool kct_colorworks_animation_step(kct_colorworks_animation *scene,
    int64_t now_milliseconds)
{
    if(scene == NULL || !scene->initialised ||
       now_milliseconds < scene->next_salvo_milliseconds) {
        return false;
    }

    // Cycle the four supported sizes in order. On a slow display, skip
    // overdue salvos instead of firing a backlog and making FPS worse.
    uint8_t count = (uint8_t)(2u + 2u * (scene->salvo_number % 4u));
    scene->last_salvo_count = count;
    scene->salvo_number++;
    scene->next_salvo_milliseconds = now_milliseconds + KCT_COLORWORKS_SALVO_PERIOD_MILLISECONDS;

    for(uint8_t index = 0u; index < KCT_COLORWORKS_MAX_ROCKETS; index++) {
        kct_colorworks_rocket *rocket = &scene->rockets[index];
        rocket->scheduled = index < count;
        if(!rocket->scheduled) {
            continue;
        }

        // Spread both launches and targets across the screen so a whole
        // group of rockets does not collapse into one overlapping burst.
        int32_t lane = (int32_t)((int64_t)scene->width * (index + 1u) /
            (count + 1u));
        int32_t jitter = (int32_t)(next_random(scene) % 41u) - 20;
        rocket->launch_x = clamp_position(lane + jitter, 10, scene->width - 10);
        jitter = (int32_t)(next_random(scene) % 71u) - 25;
        rocket->burst_x = clamp_position(lane + jitter, 44, scene->width - 22);
        rocket->launch_y = scene->height - 15;
        rocket->burst_y = scene->height / 5 +
            (int32_t)(next_random(scene) % (uint32_t)(scene->height / 5));
        rocket->starts_milliseconds = now_milliseconds + (int64_t)index * 45;
        rocket->flight_milliseconds = (uint16_t)(540u + next_random(scene) % 150u);
        rocket->explosion_milliseconds = 780u;
        rocket->palette = (uint8_t)(next_random(scene) % 8u);
    }

    return true;
}

kct_colorworks_sample kct_colorworks_animation_rocket(
    const kct_colorworks_animation *scene, uint8_t rocket_index,
    int64_t now_milliseconds)
{
    kct_colorworks_sample sample = {0};
    if(scene == NULL || !scene->initialised ||
       rocket_index >= KCT_COLORWORKS_MAX_ROCKETS) {
        return sample;
    }

    const kct_colorworks_rocket *rocket = &scene->rockets[rocket_index];
    if(!rocket->scheduled || now_milliseconds < rocket->starts_milliseconds) {
        return sample;
    }

    int64_t age = now_milliseconds - rocket->starts_milliseconds;
    sample.x = rocket->burst_x;
    sample.y = rocket->burst_y;
    if(age < rocket->flight_milliseconds) {
        // An ease-out makes the rocket slow just before it explodes.
        // Integer arithmetic keeps the same timing on all ESP32 targets.
        int64_t remaining = rocket->flight_milliseconds - age;
        int64_t ease = 1000000 -
            remaining * remaining * 1000000 /
            ((int64_t)rocket->flight_milliseconds * rocket->flight_milliseconds);
        sample.x = rocket->launch_x + (int32_t)(
            (rocket->burst_x - rocket->launch_x) * ease / 1000000);
        sample.y = rocket->launch_y + (int32_t)(
            (rocket->burst_y - rocket->launch_y) * ease / 1000000);
        sample.phase = KCT_COLORWORKS_FLIGHT;
        sample.opacity = 255u;
    } else if(age < (int64_t)rocket->flight_milliseconds +
        rocket->explosion_milliseconds) {
        sample.phase = KCT_COLORWORKS_EXPLOSION;
        sample.opacity = (uint8_t)(255u *
            (rocket->flight_milliseconds + rocket->explosion_milliseconds - age) /
            rocket->explosion_milliseconds);
    }

    return sample;
}

kct_colorworks_explosion_frame kct_colorworks_animation_explosion(
    const kct_colorworks_animation *scene, uint8_t rocket_index,
    int64_t now_milliseconds)
{
    kct_colorworks_explosion_frame frame = {0};
    if(scene == NULL || !scene->initialised ||
        rocket_index >= KCT_COLORWORKS_MAX_ROCKETS) {
        return frame;
    }
    frame.centre = kct_colorworks_animation_rocket(scene,
        rocket_index, now_milliseconds);
    if(frame.centre.phase != KCT_COLORWORKS_EXPLOSION) {
        return frame;
    }

    const kct_colorworks_rocket *rocket = &scene->rockets[rocket_index];
    const int64_t age = now_milliseconds - rocket->starts_milliseconds - rocket->flight_milliseconds;
    // One gravity division and four radii per rocket, instead of those
    // calculations being repeated sixteen times in the drawing loop.
    frame.gravity_drop = (int32_t)(age * age * (scene->height / 10) /
        ((int64_t)rocket->explosion_milliseconds * rocket->explosion_milliseconds));
    for(int32_t index = 0u; index < 4u; index++) {
        int32_t radius = scene->height * (16 + index) / 100;
        frame.distance[index] = (int32_t)(age * radius /
            rocket->explosion_milliseconds);
    }
    return frame;
}

kct_colorworks_sample kct_colorworks_animation_spark(
    const kct_colorworks_explosion_frame *frame, uint8_t spark_index)
{
    kct_colorworks_sample point = {0};
    if(frame == NULL || frame->centre.phase != KCT_COLORWORKS_EXPLOSION ||
        spark_index >= KCT_COLORWORKS_SPARKS) {
        return point;
    }
    int32_t distance = frame->distance[spark_index % 4u];
    point.x = frame->centre.x + spark_x[spark_index] * distance / 1024;
    point.y = frame->centre.y + spark_y[spark_index] * distance / 1024 +
        frame->gravity_drop;
    point.phase = KCT_COLORWORKS_EXPLOSION;
    point.opacity = frame->centre.opacity;
    return point;
}

// End of file.
