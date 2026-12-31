#!/usr/bin/env perl
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The texts of the plugins that use lib/ui/ui_texts.h, from .lang files like
# the core's: apps/plugins/APP/lang/english.lang, deutsch.lang... genlang reads
# them. APPLANG below is such a folder; the library's is lib/ui/lang. That of
# a plugin that is a single file, apps/plugins/APP.c, is apps/plugins/lang/APP.
#
#   plugin_texts.pl header TARGET APPLANG OUTDIR
#       OUTDIR/APP.h with the ids, and OUTDIR/APP_english.h with the texts
#   plugin_texts.pl rockbox TARGET APPLANG OUTDIR
#       OUTDIR/APP_rockbox.h with the English of the core's ids that are in the
#       app's source
#   plugin_texts.pl pack TARGET LANGUAGE OUTFILE APPLANG...
#       LANGUAGE's texts of all these apps as one file for the card. A text
#       that could do harm is left out, with a warning: it is English then.
#   plugin_texts.pl room NM ROCKS PACK...
#       Warns of each plugin below the folder ROCKS that is in English in a
#       language because the plugin buffer has no room for its texts. NM is the
#       toolchain's nm, a PACK what `pack` made.
#   plugin_texts.pl check TARGET APPLANG...
#       Every language: fails if a text is wrong, and lists what is missing
#
# TARGET is genlang's -t. lib/ui/ui_texts_part.h describes the file.
#
# Plugins that share their code, as the puzzles do, share a folder too, and
# each has only its own texts. "user: core" in english.lang is for all of them,
# "user: solo,keen" for those two. PUZZLES_HOW__SOLO is what solo's code finds
# as PUZZLES_HOW; every one of them needs such a text. Those without a "__"
# follow from APP_FIRST_OWN on. A plugin that defines TEXTS_FOR_solo before it
# includes the headers gets the ids of solo's own, and its texts.

use strict;
use warnings;
use Digest::MD5 qw(md5);
use Encode qw(decode FB_CROAK);
use File::Basename;
use File::Find;

my $TOOLS = dirname($0);
my $MAGIC = "RBAT";
my $VERSION = 1;
my $NO_TEXT = 0xffff;
my $MOST_BYTES = 0xfffe;        # of an app's texts: offsets have 16 bits
my @FORMS = qw(ONE TWO FEW MANY OTHER);

# The rules that tell which form goes with a number: enum plural_rule in
# lib/ui/ui_plural.h, in its order. A language not here has ONE for 1.
my @RULES = qw(one_other other one_until_1 east_slavic polish czech slovenian
    lithuanian latvian romanian arabic hebrew icelandic tagalog);
my %RULE_OF = (
    "chinese-simp" => "other", "chinese-trad" => "other", japanese => "other",
    korean => "other", thai => "other", vietnamese => "other",
    francais => "one_until_1", "portugues-brasileiro" => "one_until_1",
    hindi => "one_until_1", walon => "one_until_1",
    russian => "east_slavic", ukrainian => "east_slavic",
    srpski => "east_slavic", hrvatski => "east_slavic",
    polski => "polish", czech => "czech", slovak => "czech",
    slovenscina => "slovenian", lietuviu => "lithuanian",
    latviesu => "latvian", romaneste => "romanian", moldoveneste => "romanian",
    arabic => "arabic", hebrew => "hebrew", islenska => "icelandic",
    tagalog => "tagalog",
);

my $faults = 0;

sub fault {
    my ($file, $id, $what) = @_;
    print STDERR "$file: $id: $what\n";
    $faults++;
}

# ---- reading .lang files ----

# In genlang only the first part of a target has a text of its own win over that
# of "*". For an app that is the touchscreen: help and hints differ with it.
sub touch_first {
    my ($target) = @_;
    return $target =~ /:touchscreen(:|$)/ ? "touchscreen:$target" : $target;
}

# genlang ignores a text for any other target or feature, and so nobody would
# see that it is missing
sub check_names {
    my ($file) = @_;
    my ($id, $is_text);

    open(my $in, '<', $file) or die "$file: $!\n";
    while (<$in>) {
        $id = $1 if /^\s*id:\s*(\S+)/;
        $is_text = 1 if /^\s*<(source|dest|voice)>/;
        $is_text = 0 if m{^\s*</(source|dest|voice)>};
        next unless $is_text and /^\s*([^:<]+?)\s*:/;
        die "$file: $id: a text for \"$1\"; there are only * and touchscreen\n"
            unless $1 eq "*" or $1 eq "touchscreen";
    }
}

# A file's phrases for the target, in its order: { id, source, text }
sub read_phrases {
    my ($target, $folder, $language) = @_;
    my ($id, $source, @phrases);

    check_names("$folder/$language.lang");
    open(my $genlang, '-|', $^X, '-s', "$TOOLS/genlang", '-v', '-o',
         "-e=$folder/english.lang", "-t=" . touch_first($target), "$folder/$language.lang")
        or die "genlang: $!\n";
    while (<$genlang>) {
        chomp;
        $id = $1 if /^id: (\S+) \(\d+\)$/;
        $source = $1 if /^source: "(.*)"\s*$/;
        push @phrases, { id => $id, source => $source, text => $1 }
            if /^dest: "(.*)"\s*$/;
    }
    close($genlang) or die "genlang failed on $folder/$language.lang\n";
    return @phrases;
}

# Whose each text is, by id; none for those of "core"
sub read_users {
    my ($file) = @_;
    my ($id, %users);

    open(my $in, '<', $file) or die "$file: $!\n";
    while (<$in>) {
        $id = $1 if /^\s*id:\s*(\S+)/;
        $users{$id} = [split /,/, $1] if /^\s*user:\s*(\S+)/ and $1 ne "core";
    }
    return \%users;
}

sub name_of {
    my ($folder) = @_;
    my @path = split m{/}, $folder;
    my $name = pop @path;

    $name = pop @path if $name eq "lang";
    die "$folder: not the folder lang of an app\n"
        unless defined $name and $name =~ /^\w+$/;
    return $name;
}

# Its name in C: 2048 is p2048
sub c_name {
    return $_[0] =~ s/^(?=\d)/p/r;
}

# An app's English: its name, its phrases, and those that are forms of a plural
sub read_app {
    my ($target, $folder) = @_;
    my $name = name_of($folder);
    my @phrases = read_phrases($target, $folder, "english");
    my %place = map { $phrases[$_]{id} => $_ } 0 .. $#phrases;
    my $app = { name => $name, folder => $folder, phrases => \@phrases,
                place => \%place, plurals => [],
                users => read_users("$folder/english.lang") };

    for my $phrase (@phrases) {
        my $wrong = what_is_wrong($phrase->{text}, $phrase->{text});
        die "$folder/english.lang: $phrase->{id}: $wrong\n" if $wrong;
        find_plural($app, $1) if $phrase->{id} =~ /^(\w+)_ONE$/;
    }
    return $app;
}

# PUZZLES_HOW__SOLO -> PUZZLES_HOW
sub id_in_code {
    return $_[0] =~ s/__.*//r;
}

# What each plugin has of a folder's texts: those of all, those with an id in
# the code, and the others. Mostly it is one plugin, with everything.
sub plugins_of {
    my ($app) = @_;
    my $users = $app->{users};
    my %names = map { $_ => 1 } map { @$_ } values %$users;
    my @shared = grep { !$users->{$_->{id}} } @{$app->{phrases}};
    my ($ids, @plugins);

    return $app unless %names;
    for my $name (sort keys %names) {
        my @own = grep { my $of = $users->{$_->{id}};
                         $of and grep { $_ eq $name } @$of } @{$app->{phrases}};
        my @with_id = sort { id_in_code($a->{id}) cmp id_in_code($b->{id}) }
                      grep { $_->{id} =~ /__/ } @own;
        my $its_ids = join " ", map { id_in_code($_->{id}) } @with_id;
        $ids //= $its_ids;
        die "$app->{folder}: $name has the ids $its_ids, others $ids\n"
            if $its_ids ne $ids;
        push @plugins, { name => "$app->{name}/$name", user => $name,
            with_id => scalar(@shared) + @with_id, phrases =>
            [@shared, @with_id, grep { $_->{id} !~ /__/ } @own] };
    }
    return @plugins;
}

# A plural has all its forms in English, one after the other, so that ids and
# forms can be added up
sub find_plural {
    my ($app, $plural) = @_;
    my $first = $app->{place}{"${plural}_ONE"};

    for my $form (0 .. $#FORMS) {
        my $place = $app->{place}{"${plural}_$FORMS[$form]"};
        die "$app->{folder}/english.lang: $plural needs its forms " .
            "_ONE _TWO _FEW _MANY _OTHER in this order\n"
            unless defined $place and $place == $first + $form;
    }
    push @{$app->{plurals}}, $plural;
}

# ---- what a text may be ----

# "%s and %d%%" -> "%s %d %%". Not a "%" that is just text: "10% of it"
sub conversions {
    return join ' ', $_[0] =~ /%[-+0-9.*]*(?:hh|h|ll|l|z)?[a-zA-Z%]/g;
}

sub placeholders {
    my %found = map { $_ => 1 } $_[0] =~ /\{\d\}/g;
    return join ' ', sort keys %found;
}

# The player checks the conversions again: ui_texts_part.c
sub what_is_wrong {
    my ($english, $text) = @_;
    my $conversions = conversions($english);

    return "is empty" if $text eq "";
    return "is not UTF-8" unless eval { decode('UTF-8', my $copy = $text, FB_CROAK); 1 };
    return "has a control character or a backslash" if $text =~ /[\x00-\x1f\x7f\\]/;
    return "needs the same {1}, {2} as English" if
        placeholders($text) ne placeholders($english);
    return "" if $conversions eq "";
    return "needs '$conversions' as English has them, in this order" if
        conversions($text) ne $conversions;
    return "has a % too many for a format" if
        ($text =~ tr/%//) != ($conversions =~ tr/%//);
    return "";
}

# The signs in a number: ui_number.c. lib/ui draws no others at every size.
sub is_wrong_sign {
    my ($id, $text) = @_;
    return "has to be . or ," if $id eq "UI_DECIMAL_SIGN" and $text !~ /^[.,]$/;
    return "has to be . or , or a space or none"
        if $id eq "UI_THOUSANDS_SIGN" and $text !~ /^([., ]|none)$/;
    return "";
}

# As the core's files say it
sub is_read_from_right {
    my ($file) = @_;

    open(my $in, '<', $file) or return 0;
    return scalar grep { /^# LANGUAGE_IS_RTL/ } <$in>;
}

# The app's texts in a language, by id; only those that are right and differ
# from English
sub read_translation {
    my ($target, $app, $language) = @_;
    my $file = "$app->{folder}/$language.lang";
    my %texts;

    return {} unless -e $file;
    for my $phrase (read_phrases($target, $app->{folder}, $language)) {
        my $place = $app->{place}{$phrase->{id}};
        next unless defined $place;
        my $english = $app->{phrases}[$place]{text};
        my $wrong = what_is_wrong($english, $phrase->{text}) ||
            is_wrong_sign($phrase->{id}, $phrase->{text});
        fault($file, $phrase->{id}, $wrong) if $wrong;
        $texts{$phrase->{id}} = $phrase->{text}
            unless $wrong or $phrase->{text} eq $english;
    }
    use_other_form($app, \%texts);
    drop_half_of_signs($app, \%texts) if $app->{name} eq "ui";
    return \%texts;
}

# With one of the two signs translated and the other not, 1,234.5 could be
# "1,234,5"
sub drop_half_of_signs {
    my ($app, $texts) = @_;
    my @ids = qw(UI_DECIMAL_SIGN UI_THOUSANDS_SIGN);
    my @signs = map { $texts->{$_} // $app->{phrases}[$app->{place}{$_}]{text} } @ids;

    delete @{$texts}{@ids} if $signs[0] eq $signs[1];
}

# A form of a plural that the language doesn't have is its OTHER
sub use_other_form {
    my ($app, $texts) = @_;

    for my $plural (@{$app->{plurals}}) {
        my $other = $texts->{"${plural}_OTHER"};
        next unless defined $other;
        $texts->{"${plural}_$_"} //= $other for @FORMS;
    }
}

# ---- a set of texts, English in the plugin or a language's on the card ----

# Changes with any id or English text: a language file for other texts than the
# plugin's isn't used
sub key_of {
    my ($app) = @_;
    my @parts = map { ($_->{id}, $_->{text}) } @{$app->{phrases}};

    return unpack('V', md5(join("\0", $VERSION, $app->{name}, @parts)));
}

# Texts one after the other, each ended by a NUL, and where each starts. One
# that is there already is not stored twice, unless it is another in English:
# speech finds the English by the place.
sub lay_out {
    my ($app, @texts) = @_;
    my (%seen, @offsets);
    my $bytes = "";

    for my $i (0 .. $#texts) {
        my $text = $texts[$i];
        if (!defined $text) {
            push @offsets, $NO_TEXT;
            next;
        }
        my $pair = lc($app->{phrases}[$i]{text}) . "\0$text";
        if (!defined $seen{$pair}) {
            $seen{$pair} = length $bytes;
            $bytes .= "$text\0";
        }
        push @offsets, $seen{$pair};
    }
    die "$app->{name}: more than 64 KiB of texts\n" if length($bytes) > $MOST_BYTES;
    return ($bytes, @offsets);
}

# ---- header ----

sub write_file {
    my ($file, $content) = @_;
    open(my $out, '>:raw', $file) or die "$file: $!\n";
    print $out $content;
    close($out) or die "$file: $!\n";
}

sub c_string {
    my ($text) = @_;
    $text =~ s/"/\\"/g;
    $text =~ s/([\x80-\xff]+)/join('', map { sprintf "\\x%02x", ord } split(m{}, $1)) . '" "'/ge;
    return "\"$text\\0\"";
}

# An enum of ids that starts at $first, with the plurals among them
sub enum_of {
    my ($app, $first, @ids) = @_;
    my %is_here = map { $_ => 1 } @ids;
    my $enum = "enum {\n";

    for my $i (0 .. $#ids) {
        $enum .= "    $ids[$i]" . ($i ? "" : " = $first") . ",\n";
    }
    $enum .= "    $_ = ${_}_ONE,     /* for ui_plural() */\n"
        for grep { $is_here{"${_}_ONE"} } @{$app->{plurals}};
    return "$enum};\n";
}

# The ids of all the plugins of a folder, then for each those of its own texts
sub ids_header {
    my ($app, @plugins) = @_;
    my $first = $app->{name} eq "ui" ? "UI_FIRST_LIBRARY_TEXT" : "UI_FIRST_APP_TEXT";
    my @ids = map { id_in_code($_->{id}) } @{$plugins[0]{phrases}};
    my $first_own = uc(c_name($app->{name})) . "_FIRST_OWN";

    return enum_of($app, $first, @ids) unless $plugins[0]{user};
    my $enums = enum_of($app, $first, @ids[0 .. $plugins[0]{with_id} - 1],
                        $first_own);
    for my $plugin (@plugins) {
        my @phrases = @{$plugin->{phrases}};
        my @own = map { $_->{id} } @phrases[$plugin->{with_id} .. $#phrases];
        $enums .= "#ifdef TEXTS_FOR_$plugin->{user}\n" .
            enum_of($app, $first_own, @own) . "#endif\n" if @own;
    }
    return $enums;
}

sub write_header {
    my ($target, $folder, $outdir) = @_;
    my $app = read_app($target, $folder);
    my $name = $app->{name};
    my @plugins = plugins_of($app);
    my $made = "/* Made by tools/plugin_texts.pl from $name/lang/english.lang */\n";
    my $included = $name eq "ui" ? "lib/ui/ui_texts.h" : "plugintexts/ui.h";

    write_file("$outdir/$name.h", "$made#pragma once\n#include \"$included\"\n\n" .
               ids_header($app, @plugins));

    my $tables = "$made#ifdef UI_WHOLE_ENGLISH\n" .
                 "#include \"plugintexts/${name}_rockbox.h\"\n#endif\n";
    $tables .= "#ifdef TEXTS_STAY_ENGLISH\n" .
               "#include \"lib/ui/ui_only_english.h\"\n" .
              "#define TEXTS_LOAD ui_texts_stay_english\n#else\n" .
               "#define TEXTS_LOAD ui_texts_load\n#endif\n" if $name ne "ui";
    for my $plugin (@plugins) {
        my $table = table_of($name, $plugin);
        $table = "#ifdef TEXTS_FOR_$plugin->{user}\n$table#endif\n"
            if $plugin->{user};
        $tables .= $table;
    }
    write_file("$outdir/${name}_english.h", $tables);
}

# ---- the core's texts in an app ----

# The core's English for the target by id, without those that it doesn't have
sub core_english {
    my ($target) = @_;
    my $file = "$TOOLS/../apps/lang/english.lang";
    my ($id, @ids, %texts);

    open(my $genlang, '-|', $^X, '-s', "$TOOLS/genlang", '-v', '-o', "-e=$file",
         "-t=$target", $file) or die "genlang: $!\n";
    while (<$genlang>) {
        $id = $1 if /^id: (\S+) \(\d+\)$/;
        next unless /^dest: "(.+)"\s*$/;
        push @ids, $id;
        $texts{$id} = $1;
    }
    close($genlang) or die "genlang failed on $file\n";
    return (\@ids, \%texts);
}

# The files of an app: apps/plugins/APP/, or APP.c with its texts in lang/APP
sub sources_of {
    my ($folder) = @_;
    my @path = split m{/}, $folder;
    my $name = pop @path;

    return join("/", @path[0 .. $#path - 1], "$name.c") if $name ne "lang";
    my $app = join("/", @path);
    # Of the library: not what speaks, by clips, and not the names of the months,
    # which only an app with dates has
    return grep { !m{/tests/|/ui_speech|/ui_date|/ui_texts\.} }
        glob("$app/*.[ch] $app/*/*.[ch] $app/*/*/*.[ch]");
}

# The core's ids in the source. "LANG_MONTH_JANUARY + month" is all twelve.
sub core_ids_in {
    my ($ids, @files) = @_;
    my %place = map { $ids->[$_] => $_ } 0 .. $#$ids;
    my %is_used;

    for my $file (@files) {
        open(my $in, '<', $file) or die "$file: $!\n";
        my $code = do { local $/; <$in> };
        $is_used{$_} = 1 for $code =~ /\b(LANG_\w+)/g;
        @is_used{qw(LANG_MONTH_JANUARY LANG_WEEKDAY_SUNDAY)} = (1, 1)
            if $code =~ /\bui_(weekday|month|format_day|format_weekday)/;
    }
    for my $run (["LANG_MONTH_JANUARY", 12], ["LANG_WEEKDAY_SUNDAY", 7]) {
        my ($first, $count) = @$run;
        next unless $is_used{$first} and defined $place{$first};
        $is_used{$ids->[$place{$first} + $_]} = 1 for 0 .. $count - 1;
    }
    return grep { $is_used{$_} } @$ids;
}

sub write_rockbox_texts {
    my ($target, $folder, $outdir) = @_;
    my $name = name_of($folder);
    my $in_c = c_name($name);
    my ($ids, $texts) = core_english($target);
    my @used = core_ids_in($ids, sources_of($folder));
    my $content = "/* Made by tools/plugin_texts.pl from the LANG_... ids in $name */\n" .
        "#undef ROCKBOX_TEXTS\n";

    if (@used) {
        $content .= "#include \"lang.h\"\n" .
            "static const uint16_t ${in_c}_rockbox_ids[] = {\n" .
            join("", map { "    $_,\n" } @used) . "};\n" .
            "static const char ${in_c}_rockbox_english[] =\n" .
            join("", map { "    " . c_string($texts->{$_}) . "\n" } @used) .
            "    ;\n#define ROCKBOX_TEXTS { " . scalar(@used) .
            ", ${in_c}_rockbox_ids, ${in_c}_rockbox_english }\n";
    } else {
        $content .= "#define ROCKBOX_TEXTS { 0, NULL, NULL }\n";
    }
    write_file("$outdir/${name}_rockbox.h", $content);
}

# A plugin's English as C
sub table_of {
    my ($app_name, $plugin) = @_;
    my $name = c_name($app_name);
    my @texts = map { $_->{text} } @{$plugin->{phrases}};
    my $load = $name eq "ui" ? "NULL" : "TEXTS_LOAD";
    my ($bytes, @offsets) = lay_out($plugin, @texts);
    my $table = "static const uint16_t ${name}_offsets[] = {\n";
    $table .= "    " . join(", ", splice(@offsets, 0, 10)) . ",\n" while @offsets;
    $table .= "};\nstatic const char ${name}_english[] =\n";
    $table .= "    " . c_string($_) . "\n" for split /\0/, $bytes;
    $table .= sprintf("    ;\nconst struct ui_text_table %s_texts = {\n" .
        "    0x%08x, %d, %s_offsets, %s_english, %s,\n" .
        "#ifdef UI_WHOLE_ENGLISH\n    ROCKBOX_TEXTS\n#endif\n};\n",
        $name, key_of($plugin), scalar(@texts), $name, $name, $load);
    return $table;
}

# ---- pack ----

my @crc_table = map {
    my $value = $_;
    $value = $value & 1 ? ($value >> 1) ^ 0xedb88320 : $value >> 1 for 1 .. 8;
    $value;
} 0 .. 255;

# As rb->crc_32r() from 0xffffffff
sub checksum {
    my $value = 0xffffffff;
    $value = $crc_table[($value ^ $_) & 0xff] ^ ($value >> 8) for unpack('C*', $_[0]);
    return $value;
}

# struct ui_texts_part
sub pack_part {
    my ($plugin, $language, $texts, $from_right) = @_;
    my @ids = map { $_->{id} } @{$plugin->{phrases}};
    my ($bytes, @offsets) = lay_out($plugin, @{$texts}{@ids});
    my $rule_name = $RULE_OF{$language} // "one_other";
    my ($rule) = grep { $RULES[$_] eq $rule_name } 0 .. $#RULES;
    my $rest = pack('V v C C v*', length $bytes, scalar(@ids), $rule,
                    $from_right, @offsets) . $bytes;
    return pack('V V', key_of($plugin), checksum($rest)) . $rest;
}

sub write_language {
    my ($target, $language, $outfile, @folders) = @_;
    my ($index, $parts) = ("", "");
    my @packed;

    for my $folder (@folders) {
        my $app = read_app($target, $folder);
        my $texts = read_translation($target, $app, $language);
        my $from_right =
            is_read_from_right("$folder/$language.lang") ? 1 : 0;
        next unless %$texts;
        push @packed, [ key_of($_), pack_part($_, $language, $texts, $from_right) ]
            for plugins_of($app);
    }
    my $offset = 8 + 12 * @packed;
    for my $part (@packed) {
        my ($key, $bytes) = @$part;
        $index .= pack('V V V', $key, $offset, length $bytes);
        $parts .= $bytes;
        $offset += length $bytes;
    }
    write_file($outfile, pack('a4 v v', $MAGIC, $VERSION, scalar @packed) .
                         $index . $parts);
}

# ---- room ----

# Of the file from `pack`: is the language read from the right?
sub is_from_right {
    my ($file) = @_;
    my $pack = read_file($file);
    my (undef, $offset) = unpack('V V', substr($pack, 8, 8));
    return unpack('C', substr($pack, $offset + 15, 1));
}

# mark => bytes of the file from `pack`, where a mark is what the plugin's struct
# ui_text_table begins with: key and number of texts
sub part_sizes {
    my ($file) = @_;
    my $pack = read_file($file);
    my (undef, undef, $count) = unpack('a4 v v', $pack);
    my %bytes_of;

    for my $i (0 .. $count - 1) {
        my ($key, $offset, $bytes) = unpack('V V V', substr($pack, 8 + 12 * $i, 12));
        my $texts = unpack('v', substr($pack, $offset + 12, 2));
        $bytes_of{pack('V v', $key, $texts)} = $bytes;
    }
    return %bytes_of;
}

sub read_file {
    my ($file) = @_;
    open(my $in, '<:raw', $file) or die "$file: $!\n";
    local $/;
    return <$in>;
}

# Two hashes: name => address, and name => size of those that have one
sub symbols_in {
    my ($nm, $elf) = @_;
    my (%address, %size);

    open(my $symbols, '-|', $nm, '-S', $elf) or die "$nm: $!\n";
    while (<$symbols>) {
        next unless /^([0-9a-f]+)(?: ([0-9a-f]+))? \w (\w+)$/;
        $address{$3} = hex($1);
        $size{$3} = hex($2) if defined $2;
    }
    close($symbols) or die "$nm failed on $elf\n";
    return (\%address, \%size);
}

# The app's texts and the library's: @$marks
sub bytes_needed {
    my ($sizes, $marks) = @_;
    my $needed = 4;                             # the buffer is aligned

    $needed += (($sizes->{$_} // 0) + 3) & ~3 for @$marks;
    return $needed;
}

sub warn_of_room {
    my ($nm, $folder, @packs) = @_;
    my %sizes = map { basename($_, ".apps") => { part_sizes($_) } } @packs;
    my %from_right = map { basename($_, ".apps") => is_from_right($_) } @packs;
    my %is_mark = map { $_ => 1 } map { keys %$_ } values %sizes;
    my @elves;

    find({ no_chdir => 1, wanted => sub { push @elves, $_ if /\.elf$/ } }, $folder);
    for my $elf (sort @elves) {
        my ($address, $size) = symbols_in($nm, $elf);
        next unless $address->{ui_texts_load} and $address->{plugin_ram_end};
        my $room = $address->{plugin_ram_end} - $address->{plugin_end_addr};
        my $plugin = read_file($elf);
        my @its_marks = grep { index($plugin, $_) >= 0 } keys %is_mark;
        my $leaves_out = ($size->{ui_order_from_right} // 0) < 16;
        my @without;
        for my $language (sort keys %sizes) {
            my $lacks = bytes_needed($sizes{$language}, \@its_marks) - $room;
            if ($from_right{$language} and $leaves_out) {
                push @without, "$language (left out)";
            } elsif ($lacks > 0) {
                push @without, "$language ($lacks bytes too many)";
            }
        }
        print "warning: " . basename($elf, ".elf") . " has no room for, and " .
            "is in English in: " . join(", ", @without) . "\n" if @without;
    }
}

# ---- check ----

# The ids whose text says with a ~ that it is the English one
sub meant_as_english {
    my ($file) = @_;
    my ($id, %meant);

    open(my $in, '<', $file) or die "$file: $!\n";
    while (<$in>) {
        $id = $1 if /^\s*id: (\S+)/;
        $meant{$id} = 1 if /^\s*[^:]+: "~/;
    }
    return \%meant;
}

sub check_language {
    my ($target, $app, $language) = @_;
    my $file = "$app->{folder}/$language.lang";
    my %sources = map { $_->{id} => $_->{source} }
        read_phrases($target, $app->{folder}, $language);
    my $texts = read_translation($target, $app, $language);
    my $meant = meant_as_english($file);

    for my $phrase (@{$app->{phrases}}) {
        my ($id, $source) = ($phrase->{id}, $sources{$phrase->{id}});
        next if $id =~ /_(TWO|FEW|MANY)$/ and !defined $source;
        if (!defined $source) {
            print "$file: $id is missing\n";
        } elsif ($source ne $phrase->{source}) {
            print "$file: $id was translated from another text: \"$source\"\n";
        } elsif (!$texts->{$id} and !$meant->{$id}) {
            print "$file: $id is as in English; with a ~ before it if it should be\n";
        }
    }
}

sub check_all {
    my ($target, @folders) = @_;

    for my $folder (@folders) {
        my $app = read_app($target, $folder);
        for my $file (sort glob("$folder/*.lang")) {
            my $language = basename($file, ".lang");
            check_language($target, $app, $language) if $language ne "english";
        }
    }
    exit 1 if $faults;
}

my ($command, @arguments) = @ARGV;
$command //= "";
if ($command eq "header" and @arguments == 3) {
    write_header(@arguments);
} elsif ($command eq "rockbox" and @arguments == 3) {
    write_rockbox_texts(@arguments);
} elsif ($command eq "pack" and @arguments >= 4) {
    write_language(@arguments);
} elsif ($command eq "room" and @arguments >= 3) {
    warn_of_room(@arguments);
} elsif ($command eq "check" and @arguments >= 2) {
    check_all(@arguments);
} else {
    die "usage: plugin_texts.pl header TARGET APPLANG OUTDIR\n" .
        "       plugin_texts.pl rockbox TARGET APPLANG OUTDIR\n" .
        "       plugin_texts.pl pack TARGET LANGUAGE OUTFILE APPLANG...\n" .
        "       plugin_texts.pl room NM ROCKS PACK...\n" .
        "       plugin_texts.pl check TARGET APPLANG...\n";
}
