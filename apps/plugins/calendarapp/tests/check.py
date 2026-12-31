#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compares Calendar's dates with Python's, for every day of 1970-2099, its
repeating rules with dateutil's, for random ones, and its summer time with
that of two cities.

    check.py CALENDAR_TEST            500 rules
    check.py CALENDAR_TEST SECONDS    others for so long (dateutil is slow)"""
import datetime
import random
import subprocess
import sys
import time
import zoneinfo

from dateutil.rrule import rrulestr

EPOCH = datetime.date(1970, 1, 1)
LAST = datetime.datetime(2099, 12, 31, 23, 59)
WEEKDAYS = ["MO", "TU", "WE", "TH", "FR", "SA", "SU"]


def check_dates(program):
    lines = subprocess.run([program, "dates"], capture_output=True, text=True,
                           check=True).stdout.splitlines()
    wrong = 0
    day = EPOCH
    for line in lines:
        expected = (f"{(day - EPOCH).days} {day.isoformat()} {day.weekday()} "
                    f"{day.isocalendar()[1]} 1")
        wrong += line != expected
        day += datetime.timedelta(1)
    assert day == datetime.date(2100, 1, 1), "not all days"
    print(f"{len(lines)} days, {wrong} wrong")
    return wrong


def some(values, most):
    return random.sample(values, random.randint(1, most))


def weekdays(ordinals):
    chosen = some(WEEKDAYS, 3)
    if ordinals:
        numbers = some([1, 2, 3, 4, 5, -1, -2], 2)
        chosen = [f"{n}{day}" for n in numbers for day in chosen]
    return "BYDAY=" + ",".join(chosen)


def month_days():
    days = some(list(range(1, 32)) + [-1, -2, -5, -31], 3)
    return "BYMONTHDAY=" + ",".join(map(str, days))


def random_rule():
    frequency = random.choice(["DAILY", "WEEKLY", "MONTHLY", "YEARLY"])
    parts = [f"FREQ={frequency}"]
    if random.random() < .5:
        parts.append(f"INTERVAL={random.randint(1, 5)}")
    if random.random() < .3:
        parts.append("BYMONTH=" + ",".join(map(str, some(range(1, 13), 3))))
    by_month = frequency == "MONTHLY" or (frequency == "YEARLY" and
                                          "BYMONTH" in parts[-1])
    if random.random() < .4:
        parts.append(weekdays(by_month and random.random() < .5))
    if frequency != "WEEKLY" and random.random() < .4:
        parts.append(month_days())
    one_month = frequency == "MONTHLY" or (by_month and "," not in parts[-1])
    if one_month and random.random() < .3 and "BY" in parts[-1]:
        parts.append(f"BYSETPOS={random.choice([1, 2, 3, -1, -2])}")
    if random.random() < .3:
        parts.append("WKST=" + random.choice(WEEKDAYS))
    end = random.random()
    if end < .2:
        parts.append(f"COUNT={random.randint(1, 40)}")
    elif end < .4:
        parts.append(f"UNTIL={random.randint(1975, 2060)}0615")
    return ";".join(parts)


def expected_days(start, rule):
    days = []
    for moment in rrulestr(rule, dtstart=start):
        if moment > LAST or len(days) == 60:
            break
        days.append((moment.date() - EPOCH).days)
    return days


def check_rules(program, count):
    cases = []
    while len(cases) < count:
        start = (datetime.datetime(1970, 1, 1) +
                 datetime.timedelta(random.randint(0, 30000)))
        cases.append((start, random_rule()))
    text = "".join(f"{start:%Y%m%d} {rule}\n" for start, rule in cases)
    lines = subprocess.run([program, "rules"], input=text, text=True,
                           capture_output=True, check=True).stdout.splitlines()
    assert len(lines) == count
    wrong = unread = 0
    for (start, rule), line in zip(cases, lines):
        if line == "unread":
            unread += 1
        elif [int(day) for day in line.split()] != expected_days(start, rule):
            wrong += 1
            if wrong < 6:
                print(f"{start:%Y%m%d} {rule}\n  is {line[:90]}\n  not "
                      f"{expected_days(start, rule)[:15]}")
    print(f"{count} rules, {wrong} wrong, {unread} not read")
    return wrong


def check_zones(program, count):
    utc = datetime.timezone.utc
    first = datetime.datetime(2007, 1, 1, tzinfo=utc)
    moments = [first + datetime.timedelta(minutes=30 * i) for i in range(count)]
    text = "".join(f"{moment:%Y%m%dT%H%M%SZ}\n" for moment in moments)
    lines = subprocess.run([program, "zones"], input=text, text=True,
                           capture_output=True, check=True).stdout.splitlines()
    assert len(lines) == count
    wrong = 0
    for moment, line in zip(moments, lines):
        expected = []
        for name in "Europe/Berlin", "America/New_York":
            local = moment.astimezone(zoneinfo.ZoneInfo(name))
            expected += [(local.date() - EPOCH).days,
                         local.hour * 60 + local.minute]
        wrong += [int(number) for number in line.split()] != expected
    print(f"{count} times in two zones, {wrong} wrong")
    return wrong


if __name__ == "__main__":
    calendar_test = sys.argv[1]
    if len(sys.argv) == 2:
        random.seed(1)
        sys.exit(check_dates(calendar_test) + check_rules(calendar_test, 500) +
                 check_zones(calendar_test, 400000) != 0)
    end = time.time() + int(sys.argv[2])
    while time.time() < end:
        if check_rules(calendar_test, 500):
            sys.exit(1)
