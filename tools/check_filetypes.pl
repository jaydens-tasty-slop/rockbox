#!/usr/bin/perl
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Does a package's viewers.config fit the player's table of file types?
#   check_filetypes.pl VIEWERS_CONFIG GCC_ARGS...
# GCC_ARGS: the target's -D and -I, as for config.h. Fails if the types built
# in (apps/filetypes.c), the folder and the lines of VIEWERS_CONFIG reach
# MAX_FILETYPES: the player would drop what is beyond it. Only for players with
# HAVE_MODERN_PLUGINS; says nothing about others.
use strict;
use warnings;
use File::Basename;

my $NEARLY_FULL = 8;    # places left from which it warns

my ($viewers, @gcc_args) = @ARGV;
die "usage: check_filetypes.pl VIEWERS_CONFIG GCC_ARGS...\n" unless @gcc_args;

# C code after the preprocessor, with the target's config.h; undef if that
# doesn't work
sub preprocess {
    my ($code) = @_;
    my $temp = dirname($viewers) . "/check_filetypes.$$.c";
    open my $out, '>', $temp or die "$temp: $!\n";
    print $out $code;
    close $out;
    my $args = join ' ', map { "'$_'" } @gcc_args;
    my $result = `gcc $args -E -P -include config.h '$temp' 2>/dev/null`;
    my $worked = $? == 0;
    unlink $temp;
    return $worked ? $result : undef;
}

my $modern = preprocess("HAVE_MODERN_PLUGINS\n");
exit 0 if !defined $modern || $modern =~ /HAVE_MODERN_PLUGINS/;

# filetypes.c for this target, its includes left out: only config.h matters
my $source = dirname($0) . "/../apps/filetypes.c";
open my $in, '<', $source or die "$source: $!\n";
my $code = join '', grep { !/^\s*#\s*include/ } <$in>;
close $in;

$code = preprocess("$code\ncheck_max MAX_FILETYPES\n");
die "check_filetypes.pl: can't preprocess $source\n" unless defined $code;
$code =~ /^\s*check_max\s+(\d+)/m
    or die "check_filetypes.pl: no MAX_FILETYPES in $source\n";
my $max = $1;

my $built_in = 0;
foreach my $table ('inbuilt_audio_filetypes', 'inbuilt_filetypes') {
    $code =~ /\b$table\[\]\s*=\s*\{(.*?)\};/s
        or die "check_filetypes.pl: no $table in $source\n";
    my $entries = () = $1 =~ /"[^"]*"/g;
    $built_in += $entries;
}

# the lines that read_config_init() takes
open $in, '<', $viewers or die "$viewers: $!\n";
my $lines = grep { /^([^,]*),[^,]*,/ && $1 !~ /^\s*\?\?\?\s*$/ } <$in>;
close $in;

my $used = 1 + $built_in + $lines;
my $sum = "$used file types (1 + $built_in built in + $lines in viewers.config)"
        . " of MAX_FILETYPES, $max";
die "ERROR: $sum: the table is full\n" if $used >= $max;
warn "WARNING: $sum: nearly full\n" if $max - $used <= $NEARLY_FULL;
