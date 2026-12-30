#!/usr/bin/env python3
"""Generates menu/menuFont.h, the font of the in-game cheat menu, from the variable font Rubik (OFL, see
licenses/rubik.txt), like makeUiFont.py for the status screen. Only needed to change the font: the generated header is
in the repository.

Usage: makeMenuFont.py Rubik[wght].ttf > menu/menuFont.h     (requires Pillow)
"""
import sys
from PIL import Image, ImageDraw, ImageFont
from makeUiFont import FONTS, SYMBOLS

CELL_HEIGHT = 16
CAPITAL_Y = 3  # where the capital letters start in the cell of a glyph
TITLE_CAPITAL_Y = 2
LARGE_DIGIT_HEIGHT = 11
TITLES = ("Cheat Menu", "Description", "Cheat Search", "Results", "Cheat Name", "Edit Cheat", "Result",
          "Game Settings", "Restart Game", "Pico Launcher")


def rounded(pen, box, radius, fill):
    pen.rounded_rectangle([v * 16 for v in box], radius * 16, fill=fill)


def picture(width, height, draw):
    """Draws a picture with antialiasing. The coordinates passed to draw are in pixels."""
    image = Image.new("L", (width * 16, height * 16), 0)
    draw(ImageDraw.Draw(image))
    return image.resize((width, height), Image.BOX)


def draw_ellipsis(pen):
    for x in (0.3, 3.0, 5.7):
        rounded(pen, (x, 0, x + 1.6, 1.7), 0.5, 255)


def draw_lock(pen):
    rounded(pen, (1.3, 0, 6.7, 8), 2.7, 255)
    rounded(pen, (2.8, 1.5, 5.2, 8), 1.2, 0)
    rounded(pen, (0, 4.2, 8, 10), 1.4, 255)
    pen.rectangle([3.4 * 16, 6 * 16, 4.6 * 16, 8.2 * 16], fill=0)


def draw_folder(pen):
    rounded(pen, (0, 0, 6, 5), 1.3, 255)
    rounded(pen, (0, 1.8, 13, 10), 1.5, 255)
    pen.rectangle([1.4 * 16, 3.5 * 16, 13 * 16, 4.2 * 16], fill=0)


def draw_disc(pen):
    pen.ellipse([0, 0, 11 * 16 - 1, 11 * 16 - 1], fill=255)


def draw_ring(pen):
    draw_disc(pen)
    pen.ellipse([1.7 * 16, 1.7 * 16, 9.3 * 16, 9.3 * 16], fill=0)


# The characters after 0x7E: the picture, where it starts in the cell and its advance.
PICTURES = (
    ("ELLIPSIS", picture(8, 2, draw_ellipsis), CAPITAL_Y + 6, 8),
    ("UP", SYMBOLS[0x80], CAPITAL_Y, 7),
    ("DOWN", SYMBOLS[0x81], CAPITAL_Y, 7),
    ("LEFT", SYMBOLS[0x82], CAPITAL_Y, 7),
    ("RIGHT", SYMBOLS[0x83], CAPITAL_Y, 7),
    ("CHECK", SYMBOLS[0x84], CAPITAL_Y, 7),
    ("LOCK", picture(8, 10, draw_lock), CAPITAL_Y - 1, 8),
    ("FOLDER", picture(13, 10, draw_folder), CAPITAL_Y - 1, 13),
    ("DISC", picture(11, 11, draw_disc), CAPITAL_Y - 2, 11),
    ("RING", picture(11, 11, draw_ring), CAPITAL_Y - 2, 11),
)


def load_font(name, path):
    size, weight = next((size, weight) for font, size, weight, *_ in FONTS if font == name)
    font = ImageFont.truetype(path, size)
    font.set_variation_by_axes([weight])
    return font


def draw_text(font, text, capital_y):
    ascent = -font.getbbox("H", anchor="ls")[1]
    image = Image.new("L", (128, CELL_HEIGHT), 0)
    ImageDraw.Draw(image).text((0, capital_y + ascent), text, font=font, fill=255, anchor="ls")
    return image.point(lambda v: 0 if v < 43 else v)


def draw_title(font, title):
    """Returns the picture of a title and its width. The spaces are wider than in the font."""
    image = Image.new("L", (128, CELL_HEIGHT), 0)
    x = 0
    for word in title.split():
        image.paste(draw_text(font, word, TITLE_CAPITAL_Y), (x, 0))
        end = x + round(font.getlength(word))
        x = end + round(font.getlength(" ")) + 2
    return image, end


def draw_large_digit(font, digit):
    """Returns the picture of a digit in the size of the titles, which is up to 8 pixels wide, from its first column."""
    image = draw_text(font, digit, TITLE_CAPITAL_Y)
    left, _, right, _ = image.getbbox()
    shift = (8 - (right - left)) // 2
    cell = Image.new("L", (8, CELL_HEIGHT), 0)
    cell.paste(image.crop((left, 0, right, CELL_HEIGHT)), (shift, 0))
    return cell


def pack_rows(image, columns, top, bottom):
    """Returns the rows from top to bottom as 16-bit values of 8 pixels, for each row from left to right."""
    values = []
    for y in range(top, bottom):
        for column in range(columns):
            value = 0
            for i in range(8):
                value |= round(image.getpixel((column * 8 + i, y)) / 85) << (i * 2)
            values.append(f"0x{value:04X}")
    return values


def emit(comment, declaration, values, per_line):
    print(f"/// @brief {comment}\nstatic const {declaration} =\n{{")
    for i in range(0, len(values), per_line):
        print("    " + ", ".join(values[i:i + per_line]) + ",")
    print("};\n")


def main():
    font = load_font("Small", sys.argv[1])
    glyphs, rows = [], []
    tile_count = 0

    def add(image, advance):
        nonlocal tile_count
        box = image.getbbox() or (0, 0, 0, 0)
        columns = 2 if box[2] > 8 else 1
        glyphs.append("{ %d, %d, %d, %d, %d }" % (advance, columns, tile_count // 2, box[1], box[3] - box[1]))
        rows.extend(pack_rows(image, columns, box[1], box[3]))
        if box[3] != 0:
            tile_count += columns * CELL_HEIGHT // 8

    for code in range(0x20, 0x7F):
        # The space is one pixel wider, as on the status screen.
        add(draw_text(font, chr(code), CAPITAL_Y), round(font.getlength(chr(code))) + (code == 0x20))
    for _, image, top, advance in PICTURES:
        cell = Image.new("L", (128, CELL_HEIGHT), 0)
        cell.paste(image, (0, top))
        add(cell, advance)

    print("""#pragma once

// The font of the in-game cheat menu, generated by tools/makeMenuFont.py from the font Rubik (SIL Open Font License,
// see licenses/rubik.txt): the ASCII characters from 0x20 on, followed by symbols, and the titles of the screens in a
// larger size. A pixel has 2 bits, with the leftmost pixel in the lowest bits; a 16-bit value is a row of 8 pixels.
//
// Every glyph starts at the left edge of a cell that is 16 pixels high and 8 or 16 pixels wide. The capital letters
// start MENU_FONT_CAPITAL_Y pixels below the top of the cell.
""")
    print(f"#define MENU_FONT_CAPITAL_Y     {CAPITAL_Y}")
    print(f"#define MENU_TITLE_CAPITAL_Y    {TITLE_CAPITAL_Y}")
    print(f"#define LARGE_DIGIT_HEIGHT      {LARGE_DIGIT_HEIGHT}\n")
    print("// The number of 8x8 tiles that the cells of all glyphs with pixels take.")
    print(f"#define MENU_FONT_TILE_COUNT    {tile_count}\n")
    for i, (name, *_) in enumerate(PICTURES):
        print(f'#define {"SYMBOL_" + name:<23} "\\x{0x7F + i:02X}"')
    print("""
typedef struct
{
    u8 advance;
    u8 columns;    // 8 pixels each
    u8 cell;       // the number of columns of all glyphs with pixels before this one
    u8 top : 4;    // the first row of the cell with pixels
    u8 height : 4; // the number of rows with pixels
} menu_glyph_t;
""")
    emit("The glyphs, from the character 0x20 on.", "menu_glyph_t sGlyphs[]", glyphs, 5)
    emit("The rows of all glyphs, one glyph after the other.", "u16 sGlyphRows[]", rows, 14)

    font = load_font("Large", sys.argv[1])
    titles = [draw_title(font, title) for title in TITLES]
    columns = [(width + 7) // 8 for _, width in titles]
    for i, title in enumerate(TITLES):
        print(f"#define {'TITLE_' + title.upper().replace(' ', '_'):<23} {i}")
    print()
    emit("The width of the titles, in columns of 8 pixels.", "u8 sTitleColumns[]", [str(c) for c in columns], 14)
    values = []
    for (image, _), count in zip(titles, columns):
        values += pack_rows(image, count, 0, CELL_HEIGHT)
    emit("The rows of all titles, 16 rows each.", "u16 sTitleRows[]", values, 14)
    values = []
    for digit in "0123456789":
        values += pack_rows(draw_large_digit(font, digit), 1, TITLE_CAPITAL_Y, TITLE_CAPITAL_Y + LARGE_DIGIT_HEIGHT)
    emit("The digits in the size of the titles, LARGE_DIGIT_HEIGHT rows each.", "u16 sLargeDigitRows[]", values, 14)


if __name__ == "__main__":
    main()
