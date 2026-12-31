/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "config.h"
#include "lang.h"
#include "maths.h"
#include "units.h"
#include "plugintexts/calc.h"
#include <stddef.h>

#define COUNT(units) ((int)(sizeof(units) / sizeof((units)[0])))

static const struct unit lengths[] = {
    { CALC_MILLIMETRES, 0, "mm", 0.001, 0, false },
    { CALC_CENTIMETRES, 0, "cm", 0.01, 0, false },
    { CALC_METRES, 0, "m", 1, 0, false },
    { CALC_KILOMETRES, 0, "km", 1000, 0, false },
    { CALC_INCHES, 0, "in", 0.0254, 0, false },
    { CALC_FEET, 0, "ft", 0.3048, 0, false },
    { CALC_YARDS, 0, "yd", 0.9144, 0, false },
    { CALC_MILES, 0, "mi", 1609.344, 0, false },
    { CALC_NAUTICAL_MILES, 0, "nmi", 1852, 0, false },
};

static const struct unit masses[] = {
    { CALC_MILLIGRAMS, 0, "mg", 0.000001, 0, false },
    { CALC_GRAMS, 0, "g", 0.001, 0, false },
    { CALC_KILOGRAMS, 0, "kg", 1, 0, false },
    { CALC_TONNES, 0, "t", 1000, 0, false },
    { CALC_OUNCES, 0, "oz", 0.028349523125, 0, false },
    { CALC_POUNDS, 0, "lb", 0.45359237, 0, false },
    { CALC_STONES, 0, "st", 6.35029318, 0, false },
    { CALC_US_TONS, CALC_SYMBOL_US_TON, NULL, 907.18474, 0, false },
};

static const struct unit temperatures[] = {
    { CALC_CELSIUS, 0, "C", 1, 273.15, false },
    { CALC_FAHRENHEIT, 0, "F", 5.0 / 9, 459.67 * 5 / 9, false },
    { CALC_KELVIN, 0, "K", 1, 0, false },
};

static const struct unit areas[] = {
    { CALC_SQUARE_CENTIMETRES, CALC_SYMBOL_SQ_CM, NULL, 0.0001, 0, false },
    { CALC_SQUARE_METRES, CALC_SYMBOL_SQ_M, NULL, 1, 0, false },
    { CALC_HECTARES, 0, "ha", 10000, 0, false },
    { CALC_SQUARE_KILOMETRES, CALC_SYMBOL_SQ_KM, NULL, 1000000, 0, false },
    { CALC_SQUARE_INCHES, CALC_SYMBOL_SQ_IN, NULL, 0.00064516, 0, false },
    { CALC_SQUARE_FEET, CALC_SYMBOL_SQ_FT, NULL, 0.09290304, 0, false },
    { CALC_ACRES, 0, "ac", 4046.8564224, 0, false },
    { CALC_SQUARE_MILES, CALC_SYMBOL_SQ_MI, NULL, 2589988.110336, 0, false },
};

static const struct unit volumes[] = {
    { CALC_MILLILITRES, 0, "ml", 0.001, 0, false },
    { CALC_LITRES, 0, "l", 1, 0, false },
    { CALC_CUBIC_METRES, CALC_SYMBOL_CU_M, NULL, 1000, 0, false },
    { CALC_TEASPOONS, CALC_SYMBOL_TSP, NULL, 0.00492892159375, 0, false },
    { CALC_TABLESPOONS, CALC_SYMBOL_TBSP, NULL, 0.01478676478125, 0, false },
    { CALC_US_FLUID_OUNCES, CALC_SYMBOL_US_FL_OZ, NULL,
      0.0295735295625, 0, false },
    { CALC_US_CUPS, CALC_SYMBOL_US_CUP, NULL, 0.2365882365, 0, false },
    { CALC_US_PINTS, CALC_SYMBOL_US_PT, NULL, 0.473176473, 0, false },
    { CALC_US_GALLONS, CALC_SYMBOL_US_GAL, NULL, 3.785411784, 0, false },
    { CALC_UK_PINTS, CALC_SYMBOL_UK_PT, NULL, 0.56826125, 0, false },
    { CALC_UK_GALLONS, CALC_SYMBOL_UK_GAL, NULL, 4.54609, 0, false },
};

static const struct unit speeds[] = {
    { CALC_METRES_A_SECOND, 0, "m/s", 1, 0, false },
    { CALC_KILOMETRES_AN_HOUR, 0, "km/h", 1 / 3.6, 0, false },
    { CALC_MILES_AN_HOUR, 0, "mph", 0.44704, 0, false },
    { CALC_FEET_A_SECOND, 0, "ft/s", 0.3048, 0, false },
    { CALC_KNOTS, 0, "kn", 1852 / 3600.0, 0, false },
};

static const struct unit times[] = {
    { CALC_MILLISECONDS, 0, "ms", 0.001, 0, false },
    { CALC_SECONDS, 0, "s", 1, 0, false },
    { CALC_MINUTES, 0, "min", 60, 0, false },
    { CALC_HOURS, 0, "h", 3600, 0, false },
    { CALC_DAYS, CALC_SYMBOL_D, NULL, 86400, 0, false },
    { CALC_WEEKS, CALC_SYMBOL_WK, NULL, 604800, 0, false },
    { CALC_YEARS, CALC_SYMBOL_YR, NULL, 31557600, 0, false },
};

static const struct unit data_sizes[] = {
    { CALC_BITS, 0, "bit", 0.125, 0, false },
    { CALC_BYTES, 0, "B", 1, 0, false },
    { CALC_KILOBYTES, 0, "kB", 1e3, 0, false },
    { CALC_MEGABYTES, 0, "MB", 1e6, 0, false },
    { CALC_GIGABYTES, 0, "GB", 1e9, 0, false },
    { CALC_TERABYTES, 0, "TB", 1e12, 0, false },
    { CALC_KIBIBYTES, 0, "KiB", 1024, 0, false },
    { CALC_MEBIBYTES, 0, "MiB", 1048576, 0, false },
    { CALC_GIBIBYTES, 0, "GiB", 1073741824, 0, false },
    { CALC_TEBIBYTES, 0, "TiB", 1099511627776.0, 0, false },
};

static const struct unit energies[] = {
    { CALC_JOULES, 0, "J", 1, 0, false },
    { CALC_KILOJOULES, 0, "kJ", 1000, 0, false },
    { CALC_CALORIES, 0, "cal", 4.184, 0, false },
    { CALC_KILOCALORIES, 0, "kcal", 4184, 0, false },
    { CALC_WATT_HOURS, 0, "Wh", 3600, 0, false },
    { CALC_KILOWATT_HOURS, 0, "kWh", 3600000, 0, false },
    { CALC_BRITISH_THERMAL_UNITS, 0, "BTU", 1055.05585262, 0, false },
};

static const struct unit powers[] = {
    { CALC_WATTS, 0, "W", 1, 0, false },
    { CALC_KILOWATTS, 0, "kW", 1000, 0, false },
    { CALC_METRIC_HORSEPOWER, 0, "PS", 735.49875, 0, false },
    { CALC_HORSEPOWER, 0, "hp", 745.69987158227022, 0, false },
};

static const struct unit pressures[] = {
    { CALC_PASCALS, 0, "Pa", 1, 0, false },
    { CALC_HECTOPASCALS, 0, "hPa", 100, 0, false },
    { CALC_KILOPASCALS, 0, "kPa", 1000, 0, false },
    { CALC_BAR, 0, "bar", 100000, 0, false },
    { CALC_ATMOSPHERES, 0, "atm", 101325, 0, false },
    { CALC_POUNDS_A_SQUARE_INCH, 0, "psi", 6894.757293168361, 0, false },
    { CALC_MILLIMETRES_OF_MERCURY, 0, "mmHg", 133.322387415, 0, false },
};

static const struct unit fuels[] = {            /* base: litres a kilometre */
    { CALC_LITRES_PER_100_KM, 0, "l/100km", 0.01, 0, false },
    { CALC_KILOMETRES_A_LITRE, 0, "km/l", 1, 0, true },
    { CALC_US_MILES_A_GALLON, CALC_SYMBOL_US_MPG, NULL,
      3.785411784 / 1.609344, 0, true },
    { CALC_UK_MILES_A_GALLON, CALC_SYMBOL_UK_MPG, NULL,
      4.54609 / 1.609344, 0, true },
};

static const struct unit angles[] = {
    { CALC_DEGREES, CALC_SYMBOL_DEG, NULL, 1, 0, false },
    { CALC_RADIANS, 0, "rad", 180 / MATHS_PI, 0, false },
    { CALC_GRADIANS, 0, "gon", 0.9, 0, false },
    { CALC_TURNS, CALC_SYMBOL_TURN, NULL, 360, 0, false },
};

const struct unit_kind unit_kinds[] = {
    { CALC_LENGTH, lengths, COUNT(lengths), 3, 7 },
    { CALC_MASS, masses, COUNT(masses), 2, 5 },
    { CALC_TEMPERATURE, temperatures, COUNT(temperatures), 0, 1 },
    { CALC_AREA, areas, COUNT(areas), 1, 5 },
    { CALC_VOLUME, volumes, COUNT(volumes), 1, 8 },
    { LANG_SPEED, speeds, COUNT(speeds), 1, 2 },
    { LANG_TIME, times, COUNT(times), 3, 2 },
    { CALC_DATA, data_sizes, COUNT(data_sizes), 4, 8 },
    { CALC_ENERGY, energies, COUNT(energies), 3, 1 },
    { CALC_POWER, powers, COUNT(powers), 1, 3 },
    { CALC_PRESSURE, pressures, COUNT(pressures), 3, 5 },
    { CALC_FUEL_USE, fuels, COUNT(fuels), 0, 2 },
    { CALC_ANGLE, angles, COUNT(angles), 0, 1 },
};
const int unit_kind_count = COUNT(unit_kinds);

bool unit_convert(double value, const struct unit *from,
                  const struct unit *to, double *result)
{
    double base;

    if (from == to) {
        *result = value;
        return true;
    }
    if (from->per && value == 0)
        return false;
    base = from->per ? from->factor / value
                     : value * from->factor + from->offset;
    if (to->per && base == 0)
        return false;
    *result = to->per ? to->factor / base : (base - to->offset) / to->factor;
    /* offsets leave rounding errors behind: 32 F is 0 C */
    if (to->offset != 0 && maths_abs(*result) < 1e-12)
        *result = 0;
    return maths_is_finite(*result);
}
