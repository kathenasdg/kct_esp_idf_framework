///
/// @file test_colorworks_animation.c
///
/// @brief Verify timed rocket salvos without display hardware or LVGL.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#include <assert.h>
#include <stdint.h>
#include <string.h>

#include "colorworks_animation.h"

/// @brief Assert that rockets move from the bottom towards a high burst.
static void check_salvo(const kct_colorworks_animation *scene,
    uint8_t expected, int64_t launch_time)
{
    assert(scene->last_salvo_count == expected);
    for(uint8_t index = 0u; index < KCT_COLORWORKS_MAX_ROCKETS;
        index++) {
        const kct_colorworks_rocket *rocket = &scene->rockets[index];
        if(index >= expected) {
            assert(!rocket->scheduled);
            continue;
        }
        assert(rocket->scheduled);
        assert(rocket->launch_y == scene->height - 15);
        assert(rocket->burst_x >= 22);
        assert(rocket->burst_x <= scene->width - 22);
        assert(rocket->burst_y < scene->height / 2);
        assert(rocket->starts_milliseconds >= launch_time);
        assert(rocket->starts_milliseconds < launch_time + 400);
        assert(rocket->flight_milliseconds >= 540u);
        assert(rocket->flight_milliseconds < 690u);

        kct_colorworks_sample before = kct_colorworks_animation_rocket(
            scene, index, rocket->starts_millisecondss - 1);
        assert(before.phase == KCT_COLORWORKS_IDLE);
        kct_colorworks_sample launch = kct_colorworks_animation_rocket(
            scene, index, rocket->starts_millisecondss);
        assert(launch.phase == KCT_COLORWORKS_FLIGHT);
        assert(launch.x == rocket->launch_x);
        assert(launch.y == rocket->launch_y);

        int64_t burst_at = rocket->starts_milliseconds + rocket->flight_milliseconds;
        kct_colorworks_sample explosion = kct_colorworks_animation_rocket(
            scene, index, burst_at);
        assert(explosion.phase == KCT_COLORWORKS_EXPLOSION);
        assert(explosion.x == rocket->burst_x);
        assert(explosion.y == rocket->burst_y);
        assert(explosion.opacity == 255u);

        kct_colorworks_explosion_frame frame =
            kct_colorworks_animation_explosion(scene, index, burst_at);
        kct_colorworks_sample spark = kct_colorworks_animation_spark(
            &frame, 0u);
        assert(spark.phase == KCT_COLORWORKS_EXPLOSION);
        assert(spark.x == rocket->burst_x);
        assert(spark.y == rocket->burst_y);
        frame = kct_colorworks_animation_explosion(scene, index,
            burst_at + 390);
        spark = kct_colorworks_animation_spark(&frame, 0u);
        assert(spark.x > rocket->burst_x);
        assert(spark.opacity < 255u && spark.opacity > 0u);

        int64_t finished = burst_at + rocket->explosion_milliseconds;
        assert(kct_colorworks_animation_rocket(scene, index,
            finished).phase == KCT_COLORWORKS_IDLE);
        frame = kct_colorworks_animation_explosion(scene, index,
            finished);
        assert(kct_colorworks_animation_spark(&frame, 0u).phase ==
            KCT_COLORWORKS_IDLE);
        // Every rocket completes before the next salvo is due.
        assert(finished < launch_time + KCT_COLORWORKS_SALVO_PERIOD_MILLISECONDS);
    }
}

/// @brief Exercise all four launch counts and the no-backlog policy.
int main(void)
{
    kct_colorworks_animation scene = {0};
    assert(!kct_colorworks_animation_initialize(NULL, 480, 272, 0));
    assert(!kct_colorworks_animation_initialize(&scene, 200, 272, 0));
    assert(!kct_colorworks_animation_initialize(&scene, 480, 160, 0));
    assert(!kct_colorworks_animation_step(&scene, 0));

    assert(kct_colorworks_animation_initialize(&scene, 480, 272, 100));
    assert(!kct_colorworks_animation_step(&scene, 99));
    for(unsigned int cycle = 0u; cycle < 8u; cycle++) {
        int64_t now_milliseconds = 100 + (int64_t)cycle * 2000;
        assert(kct_colorworks_animation_step(&scene, now_milliseconds));
        check_salvo(&scene, (uint8_t)(2u + 2u * (cycle % 4u)), now_milliseconds);
        assert(!kct_colorworks_animation_step(&scene, now_milliseconds));
        assert(!kct_colorworks_animation_step(&scene, now_milliseconds + 1999));
    }

    // A late application tick cannot cause a catch-up explosion storm.
    assert(kct_colorworks_animation_step(&scene, 999999));
    assert(scene.last_salvo_count == 2u);
    assert(!kct_colorworks_animation_step(&scene, 1000000));
    assert(kct_colorworks_animation_step(&scene, 1001999));

    // The small supported screen still keeps particle positions in range.
    assert(kct_colorworks_animation_initialize(&scene, 240, 180, 0));
    assert(kct_colorworks_animation_step(&scene, 0));
    check_salvo(&scene, 2u, 0);
    assert(kct_colorworks_animation_rocket(&scene, 8u, 0).phase ==
        KCT_COLORWORKS_IDLE);
    kct_colorworks_explosion_frame invalid =
        kct_colorworks_animation_explosion(&scene, 0u, 0);
    assert(kct_colorworks_animation_spark(&invalid, 20u).phase ==
        KCT_COLORWORKS_IDLE);
    assert(kct_colorworks_animation_spark(NULL, 0u).phase ==
        KCT_COLORWORKS_IDLE);
    return 0;
}

// End of file.
