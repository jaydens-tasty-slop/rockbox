/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "qr_draw.h"

#define RADIANS(degrees) ((degrees) * M_PI / 180)
#define QUIET_CELLS 4
#define VIEW_DISTANCE 3.0       /* of the code's side: how close the eye is */
#define FINE 4                  /* samples a side in each pixel */

const struct shot plain_shot = {
    .pixels = 4, .black = 40, .white = 210
};

bool qr_code_read(FILE *file, struct qr_code *code)
{
    char row[MOST_CELLS + 3];

    if (!fgets(code->text, sizeof(code->text), file))
        return false;
    code->text[strcspn(code->text, "\n")] = 0;
    code->cells = 0;
    while (fgets(row, sizeof(row), file) && row[0] != '\n') {
        for (int x = 0; row[x] == '#' || row[x] == '.'; x++)
            code->dark[code->cells][x] = row[x] == '#';
        code->cells++;
    }
    return code->cells > 0;
}

/* Two numbers from the seed: the same picture each time */
static double uniform(unsigned *seed)
{
    return (rand_r(seed) + 1.0) / (RAND_MAX + 2.0);
}

static double normal(unsigned *seed)
{
    return sqrt(-2 * log(uniform(seed))) * cos(2 * M_PI * uniform(seed));
}

/* The desk around the code's page: patches of some greys */
static double desk(double x, double y)
{
    unsigned patch = (unsigned)(int)floor(x / 6) * 73856093u ^
                     (unsigned)(int)floor(y / 5) * 19349663u;
    return 0.2 + 0.6 * (patch / 7 % 11) / 10;
}

/* 0 black, 1 white; x and y in cells from the code's corner */
static double paper(const struct qr_code *code, double x, double y)
{
    int column = floor(x), row = floor(y);

    if (column < -QUIET_CELLS || row < -QUIET_CELLS ||
            column >= code->cells + QUIET_CELLS ||
            row >= code->cells + QUIET_CELLS)
        return desk(x, y);
    if (column < 0 || row < 0 || column >= code->cells || row >= code->cells)
        return 1;
    return !code->dark[row][column];
}

static void blur_line(float *line, float *copy, int count, int step,
                      const double *weights, int reach)
{
    for (int i = 0; i < count; i++)
        copy[i] = line[i * step];
    for (int i = 0; i < count; i++) {
        double sum = 0;
        for (int k = -reach; k <= reach; k++) {
            int from = i + k < 0 ? 0 : i + k >= count ? count - 1 : i + k;
            sum += weights[abs(k)] * copy[from];
        }
        line[i * step] = sum;
    }
}

static void blur(float *light, int width, int height, double sigma)
{
    int reach = ceil(3 * sigma);
    double *weights = malloc((reach + 1) * sizeof(double)), sum = 0;
    float *copy = malloc((width + height) * sizeof(float));

    for (int k = 0; k <= reach; k++) {
        weights[k] = exp(-k * k / (2 * sigma * sigma));
        sum += k ? 2 * weights[k] : weights[k];
    }
    for (int k = 0; k <= reach; k++)
        weights[k] /= sum;
    for (int y = 0; y < height; y++)
        blur_line(light + y * width, copy, width, 1, weights, reach);
    for (int x = 0; x < width; x++)
        blur_line(light + x, copy, height, width, weights, reach);
    free(weights);
    free(copy);
}

void qr_draw(const struct qr_code *code, const struct shot *shot,
             uint8_t *picture, int width, int height)
{
    float *light = malloc(width * height * sizeof(float));
    unsigned seed = shot->seed + 1;
    double turn_cos = cos(RADIANS(shot->turn));
    double turn_sin = sin(RADIANS(shot->turn));
    double tilt_cos = cos(RADIANS(shot->tilt));
    double tilt_sin = sin(RADIANS(shot->tilt));
    double towards_cos = cos(RADIANS(shot->tilt_towards));
    double towards_sin = sin(RADIANS(shot->tilt_towards));
    double distance = VIEW_DISTANCE * code->cells * shot->pixels;

    for (int i = 0; i < width * height; i++) {
        double sum = 0;
        for (int fine = 0; fine < FINE * FINE; fine++) {
            double x = i % width - width / 2.0 - shot->shift_x +
                       (fine % FINE + 0.5) / FINE;
            double y = i / width - height / 2.0 - shot->shift_y +
                       (fine / FINE + 0.5) / FINE;
            /* along the tilt and across it */
            double along = x * towards_cos + y * towards_sin;
            double across = -x * towards_sin + y * towards_cos;
            /* where the ray through the pixel meets the tilted page */
            double t = distance / (distance * tilt_cos - along * tilt_sin);
            along *= t;
            across *= t * tilt_cos;
            x = along * towards_cos - across * towards_sin;
            y = along * towards_sin + across * towards_cos;
            sum += paper(code,
                (x * turn_cos + y * turn_sin) / shot->pixels +
                    code->cells / 2.0,
                (-x * turn_sin + y * turn_cos) / shot->pixels +
                    code->cells / 2.0);
        }
        light[i] = sum / (FINE * FINE);
        if (shot->light_on_dark)
            light[i] = 1 - light[i];
        light[i] = shot->black + (shot->white - shot->black) * light[i];
        /* the light falls off towards the lower right */
        light[i] *= 1 - shot->uneven *
            ((double)(i % width) / width + (double)(i / width) / height) / 2;
    }
    if (shot->blur > 0)
        blur(light, width, height, shot->blur);
    for (int i = 0; i < width * height; i++) {
        double value = light[i] + shot->noise * normal(&seed);
        picture[i] = value < 0 ? 0 : value > 255 ? 255 : value + 0.5;
    }
    free(light);
}
