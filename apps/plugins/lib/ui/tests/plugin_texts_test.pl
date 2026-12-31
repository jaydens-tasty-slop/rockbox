#!/usr/bin/env perl
# SPDX-License-Identifier: GPL-2.0-or-later
# tools/plugin_texts.pl refuses what the player must not get:
#
#   plugin_texts_test.pl TOOL SAMPLE_LANG OUT
#
# Each case is the sample's German with one text changed.

use strict;
use warnings;

my ($tool, $sample, $out) = @ARGV;
my $folder = "$out/tool/sample/lang";
my $failures = 0;

# id, the new German, what the tool has to say of it; "": nothing
my @cases = (
    ["SAMPLE_PLAIN", "Los geht's", ""],
    ["SAMPLE_PLAIN", "100% los", ""],
    ["SAMPLE_PLAIN", "", "is empty"],
    ["SAMPLE_PLAIN", "Los\\n", "backslash"],
    ["SAMPLE_PLAIN", "Los\x01", "control character"],
    ["SAMPLE_PLAIN", "L\xf6s", "not UTF-8"],
    ["SAMPLE_FORMAT", "%d: %s", ""],
    ["SAMPLE_FORMAT", "%s von %d", "needs '%d %s'"],
    ["SAMPLE_FORMAT", "%d von", "needs '%d %s'"],
    ["SAMPLE_FORMAT", "%d von %s %s", "needs '%d %s'"],
    ["SAMPLE_FORMAT", "%ld von %s", "needs '%d %s'"],
    ["SAMPLE_FORMAT", "%d von %s %", "a % too many"],
    ["SAMPLE_PERCENT", "%d% von 100", "needs"],
    ["SAMPLE_VALUES", "{1} von {3}", "needs the same {1}, {2}"],
    ["SAMPLE_VALUES", "{1}", "needs the same {1}, {2}"],
    ["SAMPLE_LAPS_OTHER", "Runden", "needs '%d'"],
);

sub read_file {
    my ($file) = @_;
    local $/;
    open(my $in, '<:raw', $file) or die "$file: $!\n";
    return scalar <$in>;
}

sub write_file {
    my ($file, $content) = @_;
    open(my $to, '>:raw', $file) or die "$file: $!\n";
    print $to $content;
    close($to) or die "$file: $!\n";
}

sub check {
    my ($right, $what) = @_;
    return if $right;
    print "FAILED $what\n";
    $failures++;
}

system("mkdir", "-p", $folder) == 0 or die "$folder\n";
write_file("$folder/english.lang", read_file("$sample/english.lang"));
my $german = read_file("$sample/deutsch.lang");

# How the language is read is in the file: from the right only if it says so
sub from_right {
    my ($language) = @_;
    write_file("$folder/deutsch.lang", $language);
    system("perl $tool pack test deutsch $out/tool/packed $folder") == 0
        or die "pack\n";
    my $packed = read_file("$out/tool/packed");
    my $part = unpack("x12 V", $packed);        # where the first app is
    return unpack("C", substr($packed, $part + 15, 1));
}
check(from_right($german) == 0, "German is read from the left");
check(from_right("# LANGUAGE_IS_RTL\n$german") == 1, "one is from the right");

for my $case (@cases) {
    my ($id, $text, $wanted) = @$case;
    my $changed = $german;

    $changed =~ s/(id: $id\n.*?<dest>\n    \*: ")[^"]*/$1$text/s or die "$id\n";
    write_file("$folder/deutsch.lang", $changed);
    my $said = `perl $tool check test $folder 2>&1`;
    my $refused = $? != 0;
    my $what = "$id \"$text\": $said";
    check($refused == ($wanted ne ""), $what);
    check(index($said, $wanted) >= 0, $what);
    check($said =~ /$id/, $what) if $wanted ne "";
}
# a text for a touchscreen, and only there
sub shows {
    my ($target, $wanted) = @_;
    my $header = "$out/tool/sample_english.h";

    unlink($header);
    system("perl", $tool, "header", $target, $folder, "$out/tool") == 0 or die;
    check(index(read_file($header), "\"$wanted\\0\"") >= 0, "$target: $wanted");
}
(my $english = read_file("$sample/english.lang")) =~
    s/(<(?:source|dest)>\n    \*: "Start"\n)/$1    touchscreen: "Tap"\n/g;
write_file("$folder/english.lang", $english);
shows("test:rtc:charging", "Start");
shows("test:rtc:touchscreen:charging", "Tap");
shows("test:touchscreen", "Tap");


# Any other name stops the build: genlang would ignore the text
sub refuses_name {
    my ($name, $language) = @_;
    my %content = (english => read_file("$sample/english.lang"), deutsch => $german);

    $content{$language} =~ s/(<dest>\n    \*: ".*"\n)/$1    $name: "Tap"\n/;
    write_file("$folder/$_.lang", $content{$_}) for keys %content;
    for my $command ("header test $folder $out/tool", "check test $folder",
                     "pack test deutsch $out/tool/packed $folder") {
        next if $command =~ /^header/ and $language ne "english";
        my $said = `perl $tool $command 2>&1`;
        check($? != 0, "$command accepts $name in $language");
        check(index($said, "SAMPLE_") >= 0 && index($said, "\"$name\"") >= 0,
              "$command: $said");
    }
}
refuses_name("yp3", "english");
refuses_name("touchscreen,yp3", "english");
refuses_name("rtc", "deutsch");

# A plugin that is a single file
my $single = "$out/tool/lang/2048";
system("mkdir", "-p", $single) == 0 or die "$single\n";
write_file("$single/english.lang", read_file("$sample/english.lang"));
system("perl $tool header test $single $out/tool") == 0 or die "header\n";
check(read_file("$out/tool/2048_english.h") =~ / p2048_texts = /, "p2048_texts");
check(-e "$out/tool/2048.h", "2048.h");

# Plugins that share a folder: each has the texts of all, then its own
sub phrase {
    my ($id, $user, $text) = @_;
    return "<phrase>\n  id: $id\n  desc: test\n  user: $user\n" .
        join("", map { "  <$_>\n    *: \"$text\"\n  </$_>\n" } qw(source dest)) .
        "  <voice>\n    *: \"\"\n  </voice>\n</phrase>\n";
}

sub shared_folder {
    return phrase("SAMPLE_WORD", "red", "$_[0] word") .
        phrase("SAMPLE_HOW__RED", "red", "$_[0] red") .
        phrase("SAMPLE_ALL", "core", "$_[0] all") .
        phrase("SAMPLE_HOW__BLUE", "blue", "$_[0] blue");
}
write_file("$folder/english.lang", shared_folder("English"));
write_file("$folder/deutsch.lang", shared_folder("German"));
system("perl $tool header test $folder $out/tool") == 0 or die "header\n";
my ($ids) = read_file("$out/tool/sample.h") =~ /enum \{\s*(.*?),\s*\}/s;
$ids =~ s/ = UI_FIRST_APP_TEXT|\s//g;
check($ids eq "SAMPLE_ALL,SAMPLE_HOW,SAMPLE_FIRST_OWN", "ids: $ids");
my ($red_ids) = read_file("$out/tool/sample.h") =~
    /#ifdef TEXTS_FOR_red\nenum \{\s*(.*?),\s*\};\n#endif/s;
check($red_ids eq "SAMPLE_WORD = SAMPLE_FIRST_OWN", "red's ids: $red_ids");
my $tables = read_file("$out/tool/sample_english.h");
for my $case (["red", "all red word"], ["blue", "all blue"]) {
    my ($plugin, $wanted) = @$case;
    my ($table) = $tables =~ /#ifdef TEXTS_FOR_$plugin\n(.*?)#endif/s;
    my $texts = join " ", $table =~ /"English (\w+)\\0"/g;
    check($texts eq $wanted, "$plugin has \"$texts\"");
}
system("perl $tool pack test deutsch $out/tool/packed $folder") == 0
    or die "pack\n";
check(unpack("x6 v", read_file("$out/tool/packed")) == 2, "a part for each");
write_file("$folder/english.lang", shared_folder("English") .
           phrase("SAMPLE_GOAL__RED", "red", "Goal"));
check(system("perl $tool header test $folder $out/tool 2>/dev/null") != 0,
      "an id that only one of them has");

# Rockbox's own ids in the source, with their English: a first month is all
sub rockbox_texts {
    my ($source) = @_;
    write_file("$folder/../app.c", $source);
    system("perl $tool rockbox test:rtc $folder $out/tool") == 0 or die "rockbox\n";
    my $made = read_file("$out/tool/sample_rockbox.h");
    return join " ", $made =~ /"(\w*)\\0"/g;
}
for my $case (["ui_tr(LANG_PLAY), LANG_NO_SUCH_ID", "Play"], ["", ""],
              ["LANG_WEEKDAY_SUNDAY + day", "Sun Mon Tue Wed Thu Fri Sat"],
              ["ui_weekday(1)", "Sun Mon Tue Wed Thu Fri Sat Jan Feb Mar Apr " .
               "May Jun Jul Aug Sep Oct Nov Dec"]) {
    my ($source, $wanted) = @$case;
    my $texts = rockbox_texts($source);
    check($texts eq $wanted, "\"$source\" takes \"$texts\"");
}

# An app that counts from a text's id, "MONDAY + day", takes a wrong text when
# another is put between them: somewhere it has to say how many follow, as
# _Static_assert(SUNDAY - MONDAY == 6, "")
sub uncounted_ids {
    my ($source) = @_;
    my %counted = map { $_ => 1 } $source =~ /\bui_tr\(([A-Z]\w+)\s*\+/g;
    return join " ", sort grep {
        !/^LANG_|_FIRST_OWN$/ and $source !~ /[A-Z0-9]\s*-\s*$_\b/
    } keys %counted;
}
check(uncounted_ids("ui_tr(MONDAY + day)") eq "MONDAY", "MONDAY is counted");
check(uncounted_ids("ui_tr(MONDAY + day); SUNDAY - MONDAY == 6") eq "",
      "MONDAY says how many follow");
for my $lang (glob("../../../*/lang/english.lang ../../../lang/*/english.lang")) {
    my @sources = $lang =~ m{/lang/(\w+)/english} ? "../../../$1.c"
                : glob(($lang =~ s{lang/english.lang$}{}r) . "{*.c,*/*.c}");
    my $ids = uncounted_ids(join "", map { read_file($_) } grep { -f } @sources);
    check($ids eq "", "$lang: how many follow $ids?");
}

printf "tool: %d failed\n", $failures;
exit($failures != 0);
