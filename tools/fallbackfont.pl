#!/usr/bin/env perl
#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# This program is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation; either version 2
# of the License, or (at your option) any later version.
#
# This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
# KIND, either express or implied.
#
# Make the .bdf of the font that stands in for what another font lacks
# (HAVE_FONT_FALLBACK, firmware/font.c): 12 pixel Chinese, Japanese, Korean,
# Greek, Hebrew and more, with Arabic's joined forms and Thai from fonts that
# have them, and signs, dingbats and old Greek's letters from another small
# font. Spaces of all widths are made here. 16 rows: the firmware fits each
# glyph to the font it stands in.
#   fallbackfont.pl FONTDIR > fallback.bdf

use strict;
use warnings;

my $dir = shift @ARGV or die "usage: fallbackfont.pl FONTDIR > fallback.bdf\n";
my @sources = (
    [ "14-Rockbox-Mix.bdf", 0x0000, 0xffff ],
    [ "13-Fixed-SemiCond.bdf", 0x0e00, 0x0e7f ],
    [ "15-Adobe-Helvetica.bdf", 0x0600, 0x06ff ],
    [ "15-Adobe-Helvetica.bdf", 0xfb50, 0xfeff ],
    [ "13-Fixed-SemiCond.bdf", 0x0180, 0x30ff ],
);
# Few fonts have more than the plain space: a book's others showed as boxes.
# In pixels, for letters of 12.
my %spaces = (
    0x2000 => 6, 0x2001 => 12, 0x2002 => 6, 0x2003 => 12, 0x2004 => 4,
    0x2005 => 3, 0x2006 => 2, 0x2007 => 6, 0x2008 => 3, 0x2009 => 2,
    0x200a => 1, 0x2028 => 3, 0x2029 => 3, 0x202f => 2, 0x205f => 3,
);
my ($ascent, $descent) = (12, 4);

my %glyphs;
while (my ($code, $width) = each %spaces) {
    $glyphs{$code} = "STARTCHAR space$code\nENCODING $code\n" .
                     "SWIDTH 500 0\nDWIDTH $width 0\n" .
                     "BBX $width 1 0 0\nBITMAP\n" .
                     ($width > 8 ? "0000" : "00") . "\nENDCHAR\n";
}
foreach my $source (@sources) {
    my ($file, $first, $last) = @$source;
    open(my $in, "<", "$dir/$file") or die "$dir/$file: $!\n";
    my ($glyph, $code);
    while (<$in>) {
        if (/^STARTCHAR/) {
            ($glyph, $code) = ("", -1);
        }
        next unless defined $glyph;
        $code = $1 if /^ENCODING\s+(-?\d+)/;
        $glyph .= $_;
        if (/^ENDCHAR/) {
            # the first font that has a character draws it
            $glyphs{$code} //= $glyph if $code >= $first && $code <= $last;
            undef $glyph;
        }
    }
    close($in);
}

print "STARTFONT 2.1\n",
      "FONT rockbox-fallback\n",
      "SIZE 12 75 75\n",
      "FONTBOUNDINGBOX 25 ", $ascent + $descent, " -12 -$descent\n",
      "STARTPROPERTIES 2\n",
      "FONT_ASCENT $ascent\n",
      "FONT_DESCENT $descent\n",
      "ENDPROPERTIES\n",
      "CHARS ", scalar(keys %glyphs), "\n",
      map({ $glyphs{$_} } sort { $a <=> $b } keys %glyphs),
      "ENDFONT\n";
