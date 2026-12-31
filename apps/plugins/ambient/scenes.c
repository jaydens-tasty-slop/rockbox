/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "scene.h"

extern const struct scene embers_scene, rain_scene, stars_scene, aurora_scene,
                          lava_scene, sea_scene, drift_scene, city_scene,
                          fireworks_scene, silk_scene;

const struct scene *const scenes[SCENE_COUNT] = {
    [SCENE_EMBERS] = &embers_scene,
    [SCENE_RAIN] = &rain_scene,
    [SCENE_STARS] = &stars_scene,
    [SCENE_AURORA] = &aurora_scene,
    [SCENE_LAVA] = &lava_scene,
    [SCENE_SEA] = &sea_scene,
    [SCENE_DRIFT] = &drift_scene,
    [SCENE_CITY] = &city_scene,
    [SCENE_FIREWORKS] = &fireworks_scene,
    [SCENE_SILK] = &silk_scene,
};

int scene_look_count(const struct scene *scene)
{
    int count = 0;

    while (count < MAX_LOOKS && scene->looks[count])
        count++;
    return count;
}
