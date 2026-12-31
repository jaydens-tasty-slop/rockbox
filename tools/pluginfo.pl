#!/usr/bin/env perl
#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# Appends a plugin's name, input and icons to its .rock, for the plugin
# lists (apps/plugin_info.h has the format). A plugin in a folder of its own
# kind (CATEGORIES: arduboy_x,games/arduboy) shows the folder's icon
# (arduboy.12.bmp) if it has none. A plugin with neither a line in PLUGIN_INFO
# nor an icon is left as it is.
#
# usage: pluginfo.pl PLUGINDIR FILE.rock

use strict;
use warnings;

my @SIZES = (12, 16, 24);
my %INPUT = (touch => 1, pad => 2, keys => 3);
my $NAME_SIZE = 40;

my $FOLDER = 0x80;      # PLUGIN_ICONS_FOLDER
my ($dir, $rock) = @ARGV;
die "usage: pluginfo.pl PLUGINDIR FILE.rock\n" unless defined $rock;
my ($table, $icondir) = ("$dir/PLUGIN_INFO", "$dir/icons");
my ($plugin) = $rock =~ m{([^/]+)\.rock$} or exit 0;    # overlays have none

my ($name, $input) = ("", 0);
open(my $fh, '<', $table) or die "$table: $!\n";
while (<$fh>) {
    s/[\r\n]+$//;
    next if /^#/ or /^\s*$/;
    my ($p, $n, $i, @more) = split /,/, $_, -1;
    die "$table:$.: want plugin,name,input\n" if !defined $i or @more;
    next if $p ne $plugin;
    die "$table:$.: unknown input '$i'\n" unless $INPUT{$i};
    die "$table:$.: name too long\n" if length($n) >= $NAME_SIZE;
    ($name, $input) = ($n, $INPUT{$i});
}
close($fh);

my $collection = "";
open($fh, '<', "$dir/CATEGORIES") or die "$dir/CATEGORIES: $!\n";
while (<$fh>) {
    next unless /^\Q$plugin\E,/;
    $collection = $1 if m{,[^/]+/(\w+)\s*$};
    last;       # more lines: where it's listed, too
}
close($fh);

# palette: 16 x R, G, B, A; pixels: rows from the top, two to a byte, the
# left one in the low half
sub read_icon {
    my ($file, $px) = @_;
    open(my $f, '<:raw', $file) or die "$file: $!\n";
    my $bmp = do { local $/; <$f> };
    close($f);
    die "$file: not a BMP\n" if substr($bmp, 0, 2) ne "BM";
    my $data = unpack('V', substr($bmp, 10, 4));
    my ($w, $h, undef, $bpp, $compression) = unpack('l<l<vvV', substr($bmp, 18, 16));
    die "$file: want ${px}x$px at 32 bits, not ${w}x${h} at $bpp\n"
        if $w != $px or abs($h) != $px or $bpp != 32;
    die "$file: want uncompressed B, G, R, A\n"
        unless $compression == 0 or ($compression == 3 and
            unpack('V', substr($bmp, 54, 4)) == 0xff0000);
    my (%index, @palette, @pixels);
    for my $y (0 .. $px - 1) {
        my $row = $h < 0 ? $y : $px - 1 - $y;
        for my $x (0 .. $px - 1) {
            my ($b, $g, $r, $a) =
                unpack('C4', substr($bmp, $data + 4 * ($row * $px + $x), 4));
            my $c = $a ? pack('C4', $r, $g, $b, $a) : "\0\0\0\0";
            if (!defined $index{$c}) {
                $index{$c} = @palette;
                push @palette, $c;
            }
            push @pixels, $index{$c};
        }
    }
    die "$file: " . @palette . " colours, at most 16\n" if @palette > 16;
    push @palette, "\0\0\0\0" while @palette < 16;
    my $bits = "";
    while (my ($l, $r) = splice(@pixels, 0, 2)) {
        $bits .= chr($l | $r << 4);
    }
    return join("", @palette) . $bits;
}

my ($icons, $mask) = ("", 0);
my $own = grep { -e "$icondir/$plugin.$_.bmp" } @SIZES;
for my $i (0 .. $#SIZES) {
    my $file = "$icondir/" . ($own ? $plugin : $collection) . ".$SIZES[$i].bmp";
    next unless -e $file;
    $icons .= read_icon($file, $SIZES[$i]);
    $mask |= 1 << $i;
}
$mask |= $FOLDER if $mask and !$own;
exit 0 if $name eq "" and !$mask;

open(my $out, '>>:raw', $rock) or die "$rock: $!\n";
print $out $icons, pack("a${NAME_SIZE}CCv", $name, $input, $mask,
                        length($icons) + $NAME_SIZE + 8), "RBPI";
close($out) or die "$rock: $!\n";
