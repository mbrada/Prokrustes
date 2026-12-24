# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 REQUIRED COMPONENTS Test)

# Tests that need a QGuiApplication run without a display. On Windows, Qt Test logs to the
# debugger instead of stdout when the process has no console window, as under CI, so CTest
# would show nothing of a failing test without QT_ASSUME_STDERR_HAS_CONSOLE; and the
# offscreen platform reads fonts with FreeType from Qt's lib/fonts, which an installed Qt
# lacks there, so the tests read the system's fonts, which the window has on Windows.
set(pk_test_environment "QT_QPA_PLATFORM=offscreen;QT_ASSUME_STDERR_HAS_CONSOLE=1")
if(WIN32)
    set(pk_windows_fonts "$ENV{SystemRoot}/Fonts")
    if(NOT IS_DIRECTORY "${pk_windows_fonts}")
        set(pk_windows_fonts "C:/Windows/Fonts")
    endif()
    file(TO_CMAKE_PATH "${pk_windows_fonts}" pk_windows_fonts)
    string(APPEND pk_test_environment ";QT_QPA_FONTDIR=${pk_windows_fonts}")
endif()

function(pk_add_test name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "LIBS")
    qt_add_executable(${name} ${name}.cpp)
    # A console program on Windows too, so that CTest shows what a failing test printed.
    set_target_properties(${name} PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(${name} PRIVATE Qt6::Test ${ARG_LIBS} pk_project_options)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "${pk_test_environment}")
endfunction()

pk_add_test(tst_units LIBS Prokrustes::Core)
pk_add_test(tst_poster LIBS Prokrustes::Core)
pk_add_test(tst_marks LIBS Prokrustes::Core)
pk_add_test(tst_adjust LIBS Prokrustes::Core)
pk_add_test(tst_paper LIBS Prokrustes::Core)
pk_add_test(tst_photo LIBS Prokrustes::Core)
pk_add_test(tst_grid LIBS Prokrustes::Core)
pk_add_test(tst_labels LIBS Prokrustes::Core)
pk_add_test(tst_duplex LIBS Prokrustes::Core)
pk_add_test(tst_booklet LIBS Prokrustes::Core)
pk_add_test(tst_text LIBS Prokrustes::Core)
pk_add_test(tst_fields LIBS Prokrustes::Core)
pk_add_test(tst_contact LIBS Prokrustes::Core)
pk_add_test(tst_resolution LIBS Prokrustes::Core)
pk_add_test(tst_ink LIBS Prokrustes::Core)
pk_add_test(tst_sheetrange LIBS Prokrustes::Core)
pk_add_test(tst_preset LIBS Prokrustes::Core)
pk_add_test(tst_render LIBS Prokrustes::Render Qt6::PrintSupport)
pk_add_test(tst_imageio LIBS Prokrustes::Render)
# Writes the PNG and TIFF files it reads back with libpng and libtiff, as Qt cannot write
# all of them.
find_package(PNG REQUIRED)
find_package(TIFF REQUIRED)
pk_add_test(tst_imageregion LIBS Prokrustes::Render PNG::PNG TIFF::TIFF)
pk_add_test(tst_exif LIBS Prokrustes::Render)
pk_add_test(tst_colour LIBS Prokrustes::Render)
pk_add_test(tst_pdfcmyk LIBS Prokrustes::Render)
# Compresses an SVG drawing with zlib, as .svgz files are.
find_package(ZLIB REQUIRED)
pk_add_test(tst_vectors LIBS Prokrustes::Batch Qt6::PrintSupport ZLIB::ZLIB)
pk_add_test(tst_presetstore LIBS Prokrustes::Batch)
pk_add_test(tst_batch LIBS Prokrustes::Batch)
pk_add_test(tst_jobfile LIBS Prokrustes::Batch)
pk_add_test(tst_mainwindow LIBS Prokrustes::Ui)
pk_add_test(tst_imagefiledialog LIBS Prokrustes::Ui)
pk_add_test(tst_lengthspinbox LIBS Prokrustes::Ui)
pk_add_test(tst_cropeditor LIBS Prokrustes::Ui)
pk_add_test(tst_imagelist LIBS Prokrustes::Ui)
pk_add_test(tst_batchdialog LIBS Prokrustes::Ui)
pk_add_test(tst_printing LIBS Prokrustes::Ui)
pk_add_test(tst_translations LIBS Prokrustes::Ui)
pk_add_test(tst_actionicon LIBS Prokrustes::Ui)

# The command line runs without a display and with presets of its own, not the user's.
set(cli_environment "${pk_test_environment};PROKRUSTES_PRESETS=${CMAKE_CURRENT_BINARY_DIR}/presets")

# Command-line smoke tests on data/sample.png (300 x 200 px, 3:2), A4 with the
# default 10 mm margins and overlap: pk_add_cli_test(<name> <command> <options>...).
# EXPECT is a regex on the output; "×" is two bytes in UTF-8, so the patterns match
# it with ".+".
function(pk_add_cli_test name command)
    cmake_parse_arguments(PARSE_ARGV 2 ARG "WILL_FAIL" "EXPECT" "")
    add_test(NAME ${name}
        COMMAND prokrustes-cli ${command} ${CMAKE_CURRENT_SOURCE_DIR}/data/sample.png
                -o ${CMAKE_CURRENT_BINARY_DIR}/${name}.pdf ${ARG_UNPARSED_ARGUMENTS})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "${cli_environment}")
    if(ARG_EXPECT)
        set_tests_properties(${name} PROPERTIES PASS_REGULAR_EXPRESSION "${ARG_EXPECT}")
    endif()
    if(ARG_WILL_FAIL)
        set_tests_properties(${name} PROPERTIES WILL_FAIL TRUE)
    endif()
endfunction()

pk_add_cli_test(cli_width poster --width 500mm
    EXPECT "500 .+ 333 mm on A4 landscape: 2 .+ 2 = 4 sheets")
pk_add_cli_test(cli_fit_columns poster --columns 3
    EXPECT "811 .+ 541 mm on A4 landscape: 3 .+ 3 = 9 sheets")
pk_add_cli_test(cli_fit_grid poster --columns 2 --rows 2
    EXPECT "544 .+ 363 mm on A4 landscape: 2 .+ 2 = 4 sheets")
pk_add_cli_test(cli_thin_strip_note poster --width 560mm
    EXPECT "last column is only 20 mm wide")
pk_add_cli_test(cli_rejects_size_and_sheets poster --width 500mm --columns 3 WILL_FAIL)
pk_add_cli_test(cli_rejects_zero_columns poster --columns 0 WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_length poster --width 10km WILL_FAIL)
pk_add_cli_test(cli_custom_paper poster --columns 2 --paper 300x200mm --margin 5mm --overlap 0
    EXPECT "580 .+ 387 mm on 300 .+ 200 mm landscape: 2 .+ 3 = 6 sheets")
pk_add_cli_test(cli_poster_crop poster --crop 0,0,50,100 --columns 1 --rows 1
    EXPECT "190 .+ 253 mm on A4 portrait: 1 .+ 1 = 1 sheets")
pk_add_cli_test(cli_rejects_bad_crop poster --crop 50,0,60,100 --columns 1 WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_rotate poster --rotate left --columns 1 WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_mirror poster --mirror sideways --columns 1 WILL_FAIL)
pk_add_cli_test(cli_rejects_photo_option poster --size 100x150mm --columns 1 WILL_FAIL)

pk_add_cli_test(cli_photo_fit photo
    EXPECT "277 .+ 185 mm on A4 landscape, 28 dpi")
pk_add_cli_test(cli_photo_size photo --size 100x150mm
    EXPECT "150 .+ 100 mm on A4 portrait, 51 dpi")
pk_add_cli_test(cli_photo_turned photo --size 100x150mm --rotate 90
    EXPECT "100 .+ 150 mm on A4 portrait")
pk_add_cli_test(cli_photo_mirrored photo --size 100x150mm --mirror both --rotate 90
    EXPECT "100 .+ 150 mm on A4 portrait")
# Straightened by 1.5 degrees, 300 x 200 px keep 287 x 192 px of the same shape.
pk_add_cli_test(cli_photo_edited photo --rotate 1.5 --brightness 20 --contrast -10 --gamma 1.3
    --saturation 30
    EXPECT "277 .+ 185 mm on A4 landscape, 26 dpi")
pk_add_cli_test(cli_rejects_bad_brightness photo --brightness 150 WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_gamma photo --gamma 0 WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_saturation photo --saturation -101 WILL_FAIL)
pk_add_cli_test(cli_photo_fill photo --fill --orientation portrait
    EXPECT "note: 54 % of the image is cut off")
pk_add_cli_test(cli_rejects_poster_option photo --columns 2 WILL_FAIL)
pk_add_cli_test(cli_rejects_size_and_fill photo --size 100x150mm --fill WILL_FAIL)
pk_add_cli_test(cli_rejects_photo_too_large photo --size 300x400mm WILL_FAIL)
pk_add_cli_test(cli_photo_bleed photo --size 100x150mm --bleed 3mm --registration-marks
    EXPECT "150 .+ 100 mm on A4 portrait")
pk_add_cli_test(cli_poster_bleed poster --columns 2 --bleed 3mm
    EXPECT "2 .+ 2 = 4 sheets")
pk_add_cli_test(cli_rejects_bleed_past_margin poster --columns 2 --bleed 20mm WILL_FAIL)
# 300 px across 50 mm are 152 dpi; --dpi 100 reduces the image for the PDF.
pk_add_cli_test(cli_photo_dpi photo --size 50x33mm --dpi 100
    EXPECT "50 .+ 33 mm on A4 portrait, 152 dpi, printed at 100 dpi")
pk_add_cli_test(cli_rejects_low_dpi photo --dpi 20 WILL_FAIL)
# Images below the minimum resolution are named; the PDF is written all the same.
pk_add_cli_test(cli_warns_soft_photo photo
    EXPECT "warning: the image prints at 28 dpi, below 150 dpi: the print will look soft")
pk_add_cli_test(cli_warns_soft_poster poster --columns 2 --min-dpi 50
    EXPECT "warning: the image prints at [0-9]+ dpi, below 50 dpi")
pk_add_cli_test(cli_min_dpi photo --size 50x33mm --min-dpi 100 EXPECT "152 dpi")
set_tests_properties(cli_min_dpi PROPERTIES FAIL_REGULAR_EXPRESSION "warning")
pk_add_cli_test(cli_rejects_bad_min_dpi photo --min-dpi 10 WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_dpi poster --columns 2 --dpi high WILL_FAIL)
pk_add_cli_test(cli_rejects_registration_for_poster poster --columns 2 --registration-marks
    WILL_FAIL)
# Only some sheets: by number and by the name printed on a poster sheet (B3 is the sixth).
pk_add_cli_test(cli_poster_sheets poster --columns 3 --sheets B3,1
    EXPECT "note: only sheets 1, 6 of 9 are in the PDF")
pk_add_cli_test(cli_rejects_missing_sheet poster --columns 3 --sheets 10 WILL_FAIL)
pk_add_cli_test(cli_poster_assembly poster --columns 3 --assembly-sheet --sheets 10
    EXPECT "note: sheet 10 shows how the sheets go together")
pk_add_cli_test(cli_rejects_assembly_for_photo photo --assembly-sheet WILL_FAIL)
pk_add_cli_test(cli_rejects_sheets_for_batch batch --preset a4-poster-3x3 --sheets 1 WILL_FAIL)

# grid and contact take more images: further copies of the sample come after the options.
set(sample ${CMAKE_CURRENT_SOURCE_DIR}/data/sample.png)

# CMYK PDF/X-4 for a press; check_pdfx.cmake below checks the files.
pk_add_cli_test(cli_grid_cmyk grid --cell 9x13cm --bleed 2mm --cut-lines --registration-marks
                --cmyk ${sample} ${sample}
    EXPECT "3 photos on 1 sheet")
pk_add_cli_test(cli_poster_profile poster --columns 2 --profile fogra47 --intent perceptual
                --no-bpc
    EXPECT "2 .+ 2 = 4 sheets")
pk_add_cli_test(cli_photo_profile_file photo --bleed 3mm --registration-marks
                --profile ${PROJECT_SOURCE_DIR}/src/render/profiles/PSO_Uncoated_ISO12647_bas.ICC
    EXPECT "on A4 landscape")
pk_add_cli_test(cli_rejects_unknown_profile photo --profile glossy WILL_FAIL)
pk_add_cli_test(cli_rejects_rgb_profile photo --profile ${CMAKE_CURRENT_SOURCE_DIR}/data/sample.png
    WILL_FAIL)
pk_add_cli_test(cli_rejects_intent_without_cmyk photo --intent perceptual WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_intent photo --cmyk --intent vivid WILL_FAIL)
# rich-black.jpg is a CMYK JPEG without a profile, 150 x 100 px: a band of all four inks in
# full, 400 %, on its left third, pale blue elsewhere with two specks of 400 % too small to
# count. It goes into a CMYK PDF unchanged, so its ink is checked against the limit.
set(rich_black ${CMAKE_CURRENT_SOURCE_DIR}/data/cmyk/rich-black.jpg)
pk_add_cli_test(cli_grid_ink grid --cell 9x13cm --cmyk ${rich_black}
    EXPECT "warning: .+rich-black.jpg has up to 400 % ink, over the limit of 330 %")
pk_add_cli_test(cli_grid_ink_uncoated grid --cell 9x13cm --profile fogra47 --ink-limit 380%
                ${rich_black}
    EXPECT "rich-black.jpg has up to 400 % ink, over the limit of 380 %")
pk_add_cli_test(cli_grid_reduce_ink grid --cell 9x13cm --cmyk --reduce-ink ${rich_black}
    EXPECT "note: the ink of .+rich-black.jpg, up to 400 %, is reduced to the limit of 330 %")
pk_add_cli_test(cli_rgb_grid_ink grid --cell 9x13cm ${rich_black}
    EXPECT "2 photos on 1 sheet")
set_tests_properties(cli_rgb_grid_ink PROPERTIES FAIL_REGULAR_EXPRESSION "% ink")
pk_add_cli_test(cli_rejects_ink_limit_without_cmyk photo --ink-limit 300 WILL_FAIL)
pk_add_cli_test(cli_rejects_reduce_ink_without_cmyk photo --reduce-ink WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_ink_limit photo --cmyk --ink-limit 450 WILL_FAIL)
pk_add_cli_test(cli_grid_cell grid --cell 9x13cm --bleed 2mm --cut-lines ${sample} ${sample}
    EXPECT "2 .+ 2 cells of 90 .+ 130 mm on A4 portrait: 3 photos on 1 sheet")
pk_add_cli_test(cli_grid_count grid --columns 3 --rows 1 --fit --no-rotate
                --orientation landscape
    EXPECT "3 .+ 1 cells of 92.3 .+ 190 mm on A4 landscape: 1 photo on 1 sheet")
pk_add_cli_test(cli_grid_pages grid --columns 2 --rows 1 ${sample} ${sample}
    EXPECT "3 photos on 2 sheets")
# Named as the window and batches name PDFs: a grid of several images after their folder.
add_test(NAME cli_grid_default_name
    COMMAND prokrustes-cli grid --columns 2 --rows 1 ${sample} ${sample}
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(cli_grid_default_name PROPERTIES
    ENVIRONMENT "${cli_environment}"
    PASS_REGULAR_EXPRESSION "-> data-grid.pdf")
# Step and repeat: business cards ten to a sheet, and a sheet of labels with no gap
# between the rows.
pk_add_cli_test(cli_grid_copies grid --cell 85x55mm --margin 5mm --copies 7 ${sample}
    EXPECT "2 .+ 5 cells of 85 .+ 55 mm on A4 portrait: 2 photos, 7 copies each, on 2 sheets")
pk_add_cli_test(cli_grid_labels grid --cell 63.5x38.1mm --margin 7mm --orientation portrait
                --gap 2.54mm --row-gap 0 --copies fill --no-marks
    EXPECT "3 .+ 7 cells of 63.5 .+ 38.1 mm on A4 portrait: 1 photo, 21 copies each, on 1 sheet")
# A built-in label sheet by any of its codes or its key: the cells where its labels are.
pk_add_cli_test(cli_grid_label_sheet grid --labels l7160 --copies fill
    EXPECT "3 .+ 7 labels of 63.5 .+ 38.1 mm on A4 portrait: 1 photo, 21 copies each, on 1 sheet")
pk_add_cli_test(cli_grid_label_sheet_letter grid --labels letter-30-2.625x1in --cut-lines
    EXPECT "3 .+ 10 labels of 66.7 .+ 25.4 mm on Letter portrait")
pk_add_cli_test(cli_rejects_label_sheet_and_cells grid --labels L7160 --cell 9x13cm WILL_FAIL)
pk_add_cli_test(cli_rejects_label_sheet_and_paper grid --labels 5160 --paper A4 WILL_FAIL)
pk_add_cli_test(cli_rejects_unknown_label_sheet grid --labels L9999 WILL_FAIL)
# The margin asked for is wider than the paper beside the labels.
pk_add_cli_test(cli_rejects_labels_inside_margin grid --labels "Herma 4677" --margin 10mm
    EXPECT "do not fit inside the margins")
# 10 x 15 cm on A4: two upright, and with --mixed a third across below them.
pk_add_cli_test(cli_grid_mixed grid --cell 10x15cm --margin 5mm --mixed --cut-lines ${sample}
                ${sample}
    EXPECT "2 .+ 1 cells of 100 .+ 150 mm and 1 .+ 1 turned on A4 portrait: 3 photos on 1 sheet")
pk_add_cli_test(cli_rejects_mixed_columns grid --columns 2 --rows 2 --mixed WILL_FAIL)
pk_add_cli_test(cli_rejects_mixed_without_turning grid --cell 10x15cm --mixed --no-rotate
    WILL_FAIL)
pk_add_cli_test(cli_rejects_no_copies grid --copies 0 WILL_FAIL)
# The limits are those of the window and of preset files (core/preset.h).
pk_add_cli_test(cli_rejects_too_many_copies grid --copies 1000
    EXPECT "--copies needs a whole number from 1 to 999, or fill")
pk_add_cli_test(cli_rejects_too_many_columns grid --columns 51
    EXPECT "--columns needs a whole number from 1 to 50")
pk_add_cli_test(cli_rejects_wide_margin photo --margin 101mm
    EXPECT "--margin takes a length from 0 to 100 mm")
pk_add_cli_test(cli_rejects_far_back_offset grid --backs last --back-offset 25mm,0 ${sample}
    EXPECT "--back-offset takes lengths from -20 to 20 mm")
# Keys in any case, as in preset files; a photo goes to any of nine positions.
pk_add_cli_test(cli_photo_keys_any_case photo --orientation Portrait --align Bottom-Right
                --size 100x150mm
    EXPECT "150 .+ 100 mm on A4 portrait")
# Business cards with the last image on every back, the paper turned over on its short edge.
pk_add_cli_test(cli_grid_backs grid --cell 85x55mm --margin 5mm --copies fill --backs last
                --flip short-edge --back-offset 0.5mm,-0.3mm ${sample}
    EXPECT "2 .+ 5 cells of 85 .+ 55 mm on A4 portrait: 1 photo, 10 copies each, on 1 sheet with backs \\(short edge\\)")
pk_add_cli_test(cli_grid_pairs_warns grid --columns 2 --rows 1 --backs pairs ${sample} ${sample}
    EXPECT "warning: the last image has no back")
# The warnings of the window's summary: a sheet chosen without its back, marks without room.
pk_add_cli_test(cli_grid_backs_unpaired grid --columns 2 --rows 1 --backs last --sheets 1
                ${sample} ${sample}
    EXPECT "warning: sheet 1 goes without its other side")
pk_add_cli_test(cli_grid_no_room_for_marks grid --columns 2 --rows 1 ${sample}
    EXPECT "note: the grid leaves no room for crop marks in the margins: try --cut-lines")
pk_add_cli_test(cli_photo_no_room_for_marks photo --margin 2mm --registration-marks
    EXPECT "note: some registration marks are left out")
pk_add_cli_test(cli_rejects_backs_alone grid --backs last WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_backs grid --backs first ${sample} WILL_FAIL)
pk_add_cli_test(cli_rejects_flip_without_backs grid --flip short-edge ${sample} WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_flip grid --backs last --flip left ${sample} WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_back_offset grid --backs last --back-offset 1mm ${sample}
    WILL_FAIL)
pk_add_cli_test(cli_rejects_backs_for_photo photo --backs last WILL_FAIL)
pk_add_cli_test(cli_rejects_copies_for_contact contact --copies 2 WILL_FAIL)
# Captions and a watermark; the sample PNG has no date taken, so its caption names it alone.
pk_add_cli_test(cli_photo_caption photo --caption name --watermark PROOF
    EXPECT "277 .+ 185 mm on A4 landscape")
pk_add_cli_test(cli_grid_text grid --columns 2 --rows 2 --caption name-date --caption-at top-left
                --caption-size 12 --caption-colour black-on-white --watermark PROOF
                --watermark-colour black --watermark-opacity 40% ${sample}
    EXPECT "warning: 2 photos have no date taken in the file")
pk_add_cli_test(cli_grid_text_cmyk grid --cell 9x13cm --cmyk --caption-text "© 2026"
                --caption-colour black --watermark PROOF --watermark-colour black)
pk_add_cli_test(cli_contact_watermark contact --watermark PROOF
    EXPECT "1 photo on 1 sheet")
pk_add_cli_test(cli_rejects_caption_shape_alone photo --caption-at top WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_caption photo --caption exif WILL_FAIL)
pk_add_cli_test(cli_rejects_caption_and_text photo --caption name --caption-text Hi WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_caption_position photo --caption name --caption-at corner
    WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_caption_size photo --caption name --caption-size 100 WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_caption_colour photo --caption name --caption-colour red WILL_FAIL)
pk_add_cli_test(cli_rejects_opacity_alone grid --watermark-opacity 50 WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_opacity grid --watermark PROOF --watermark-opacity 0 WILL_FAIL)
pk_add_cli_test(cli_rejects_bad_watermark_colour grid --watermark PROOF
                --watermark-colour black-on-white WILL_FAIL)
pk_add_cli_test(cli_rejects_caption_for_contact contact --caption name WILL_FAIL)
pk_add_cli_test(cli_rejects_watermark_for_poster poster --watermark PROOF --columns 1 WILL_FAIL)
# Variable data: a card or a sheet for each row of a CSV file, with the text fields,
# numbering and picture column of a preset (data/variable).
set(variable ${CMAKE_CURRENT_SOURCE_DIR}/data/variable)
pk_add_cli_test(cli_grid_data grid --data ${variable}/guests.csv --fields ${variable}/badges.json
                --cell 85x55mm --margin 5mm --min-dpi 50
    EXPECT "2 .+ 5 cells of 85 .+ 55 mm on A4 portrait: 12 cards from guests.csv on 2 sheets")
set_tests_properties(cli_grid_data PROPERTIES FAIL_REGULAR_EXPRESSION "warning")
pk_add_cli_test(cli_photo_data photo --data ${variable}/winners.csv
                --fields ${variable}/certificate.json --fill --margin 0
    EXPECT "297 .+ 210 mm on A4 landscape, 3 sheets from winners.csv, ")
# A font this computer lacks prints in a default one, with a warning.
add_test(NAME cli_photo_data_font
    COMMAND prokrustes-cli photo ${CMAKE_CURRENT_SOURCE_DIR}/data/sample.png
            --data ${variable}/winners.csv --fields ${variable}/certificate.json
            -o ${CMAKE_CURRENT_BINARY_DIR}/cli_photo_data_font.pdf)
set_tests_properties(cli_photo_data_font PROPERTIES
    ENVIRONMENT "${cli_environment}"
    PASS_REGULAR_EXPRESSION "warning: the font \"Prokrustes Imaginary Sans\" is not on this computer")
pk_add_cli_test(cli_grid_data_problems grid --data ${variable}/broken.csv
                --fields ${variable}/badges.json --columns 2 --rows 1
    EXPECT "broken.csv has no column \"Company\".+missing.png: Row 1 of broken.csv.+2 cards from broken.csv on 1 sheet")
# Numbered tickets without data: the copies make the pieces.
pk_add_cli_test(cli_grid_numbered grid --fields ${variable}/badges.json --cell 85x55mm
                --margin 5mm --copies fill
    EXPECT "1 photo, 10 copies each, on 1 sheet")
pk_add_cli_test(cli_batch_data batch --preset ${variable}/badges.json --data ${variable}/guests.csv
    EXPECT "12 cards from guests.csv with Badges: 2 sheets in 1 PDF")
pk_add_cli_test(cli_rejects_copies_with_data grid --data ${variable}/guests.csv --copies 2
    WILL_FAIL)
pk_add_cli_test(cli_rejects_missing_data grid --data ${variable}/none.csv WILL_FAIL)
pk_add_cli_test(cli_rejects_preset_without_fields grid --fields a4-poster-3x3 WILL_FAIL)
pk_add_cli_test(cli_rejects_data_for_poster poster --columns 2 --data ${variable}/guests.csv
    WILL_FAIL)
pk_add_cli_test(cli_rejects_fields_for_contact contact --fields ${variable}/badges.json WILL_FAIL)
pk_add_cli_test(cli_rejects_data_for_booklet_batch batch --preset a5-booklet-on-a4
                --data ${variable}/guests.csv ${sample}
    EXPECT "--data does not apply to a booklet preset")
# An address on each label of a sheet: 25 addresses fill a sheet of 21 and four of the next.
add_test(NAME cli_grid_address_labels
    COMMAND prokrustes-cli grid ${variable}/blank.png --labels herma-4677
            --data ${variable}/addresses.csv --fields ${variable}/address-labels.json
            -o ${CMAKE_CURRENT_BINARY_DIR}/cli_grid_address_labels.pdf)
set_tests_properties(cli_grid_address_labels PROPERTIES
    ENVIRONMENT "${cli_environment}"
    PASS_REGULAR_EXPRESSION "3 .+ 7 labels of 63.5 .+ 38.1 mm on A4 portrait: 25 cards from addresses.csv on 2 sheets"
    FAIL_REGULAR_EXPRESSION "warning")
pk_add_cli_test(cli_batch_address_labels batch --preset ${variable}/address-labels.json
                --data ${variable}/addresses.csv
    EXPECT "25 cards from addresses.csv with Address labels: 2 sheets in 1 PDF")
# Named after the data file, as the window and batches name such PDFs.
add_test(NAME cli_grid_data_default_name
    COMMAND prokrustes-cli grid ${sample} --data ${variable}/guests.csv
            --fields ${variable}/badges.json
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(cli_grid_data_default_name PROPERTIES
    ENVIRONMENT "${cli_environment}"
    PASS_REGULAR_EXPRESSION "-> guests-grid.pdf")
pk_add_cli_test(cli_grid_skips_unreadable grid --cell 9x13cm ${CMAKE_CURRENT_LIST_FILE}
    EXPECT "cannot open .+ its cell stays empty")
# Booklets: six 3:2 pages and two blanks before the last on two sheets, each with its back;
# the crop marks take 6.5 mm beside the pages inside the 10 mm margins.
pk_add_cli_test(cli_booklet booklet ${sample} ${sample} ${sample} ${sample} ${sample}
    EXPECT "8 pages of 132 .+ 88 mm on A4 landscape: 2 sheets, both sides turned on the short edge, [0-9]+ dpi or finer -> .+note: 2 blank pages go before the last page")
pk_add_cli_test(cli_booklet_signatures booklet --binding Signatures --sheets-per-signature 1
                --bleed 3mm --registration-marks --watermark PROOF
                ${sample} ${sample} ${sample} ${sample} ${sample} ${sample} ${sample}
    EXPECT "8 pages of .+ on A4 landscape: 2 sheets, 2 signatures, both sides turned on the short edge")
pk_add_cli_test(cli_booklet_creep booklet --paper-thickness 0.1mm --no-marks
                ${sample} ${sample} ${sample} ${sample} ${sample} ${sample} ${sample}
    EXPECT "note: for creep, the pages of the innermost sheets move 0.10 mm toward the fold")
pk_add_cli_test(cli_booklet_upright booklet --orientation portrait ${sample}
    EXPECT "4 pages of .+ on A4 portrait: 1 sheet, both sides turned on the long edge")
pk_add_cli_test(cli_booklet_skips_unreadable booklet ${CMAKE_CURRENT_LIST_FILE}
    EXPECT "cannot open .+ its page stays blank")
pk_add_cli_test(cli_rejects_signature_sheets_alone booklet --sheets-per-signature 2
    EXPECT "--sheets-per-signature applies to signatures: add --binding signatures")
pk_add_cli_test(cli_rejects_too_many_signature_sheets booklet --binding signatures
                --sheets-per-signature 17
    EXPECT "--sheets-per-signature needs a whole number from 1 to 16")
pk_add_cli_test(cli_rejects_bad_binding booklet --binding spiral
    EXPECT "--binding takes saddle or signatures: spiral")
pk_add_cli_test(cli_rejects_thick_paper booklet --paper-thickness 2mm
    EXPECT "--paper-thickness takes a length from 0 to 1 mm")
# Folded twice: four 3:2 pages to each side, heads to heads, bound at the left or the right.
pk_add_cli_test(cli_booklet_quarto booklet --folds 2 --margin 0 --no-marks
                ${sample} ${sample} ${sample} ${sample}
    EXPECT "8 pages of 148.5 .+ 99 mm on A4 landscape folded twice: 1 sheet, both sides turned on the short edge.+note: fold each sheet across its middle with the first page outside")
pk_add_cli_test(cli_booklet_octavo_right booklet --folds 3 --binding-edge right
                --binding signatures --sheets-per-signature 1 --paper-thickness 0.1mm
                ${sample} ${sample} ${sample} ${sample} ${sample} ${sample} ${sample} ${sample}
                ${sample} ${sample} ${sample} ${sample} ${sample} ${sample} ${sample} ${sample}
    EXPECT "32 pages of .+ folded three times: 2 sheets, 2 signatures, bound at the right, .+note: for creep, the pages of the innermost leaves move 0.30 mm toward the spine")
# A6 pages, turned to the pages' shape, against the fold of a sheet lying across.
pk_add_cli_test(cli_booklet_page_size booklet --page-size A6 --margin 0
    EXPECT "4 pages of 148 .+ 105 mm on A4 landscape: 1 sheet")
pk_add_cli_test(cli_rejects_large_pages booklet --folds 2 --page-size A5
    EXPECT "The pages are larger than the folded sheet")
pk_add_cli_test(cli_rejects_bad_folds booklet --folds 4
    EXPECT "--folds takes 1, 2 or 3: 4")
pk_add_cli_test(cli_rejects_bad_binding_edge booklet --binding-edge top
    EXPECT "--binding-edge takes left or right: top")
pk_add_cli_test(cli_rejects_bad_page_size booklet --page-size 5x100mm
    EXPECT "--page-size")
pk_add_cli_test(cli_rejects_folds_for_grid grid --folds 2 WILL_FAIL)
pk_add_cli_test(cli_rejects_binding_for_grid grid --binding saddle WILL_FAIL)
pk_add_cli_test(cli_rejects_cut_lines_for_booklet booklet --cut-lines WILL_FAIL)
pk_add_cli_test(cli_rejects_caption_for_booklet booklet --caption name WILL_FAIL)
pk_add_cli_test(cli_rejects_gap_inside_bleed grid --cell 9x13cm --bleed 3mm --gap 2mm WILL_FAIL)
pk_add_cli_test(cli_rejects_cell_and_columns grid --cell 9x13cm --columns 2 WILL_FAIL)
pk_add_cli_test(cli_rejects_grid_option_for_photo photo --cell 9x13cm WILL_FAIL)
pk_add_cli_test(cli_rejects_two_images_for_photo photo ${sample} WILL_FAIL)
pk_add_cli_test(cli_contact_images contact --title Samples --no-captions ${sample}
    EXPECT "4 .+ 5 photos per sheet on A4 landscape: 2 photos on 1 sheet")
pk_add_cli_test(cli_rejects_bleed_for_contact contact --bleed 3mm WILL_FAIL)
pk_add_cli_test(cli_rejects_min_dpi_for_contact contact --min-dpi 100 WILL_FAIL)
pk_add_cli_test(cli_grid_warns_soft grid --cell 9x13cm ${sample}
    EXPECT "warning: .+sample.png prints at [0-9]+ dpi, below 150 dpi: it will look soft")
# A folder stands for the images in it.
add_test(NAME cli_contact_folder
    COMMAND prokrustes-cli contact ${CMAKE_CURRENT_SOURCE_DIR}/data
            -o ${CMAKE_CURRENT_BINARY_DIR}/cli_contact_folder.pdf)
set_tests_properties(cli_contact_folder PROPERTIES
    ENVIRONMENT "${cli_environment}"
    PASS_REGULAR_EXPRESSION "4 .+ 5 photos per sheet on A4 portrait: 1 photo on 1 sheet")

# Drawings that stay vectors print sharp at any size: no resolution, no warning about one.
# Those rendered, for a press or with changed tones, print at the print resolution. PDFs
# stand for each of their pages, "#page=" names one; data/vector/cards.pdf is a business
# card of 91 x 61 mm with a 3 mm bleed and a TrimBox, and its back.
set(vector ${CMAKE_CURRENT_SOURCE_DIR}/data/vector)
function(pk_add_vector_test name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "WILL_FAIL" "EXPECT" "")
    add_test(NAME ${name}
        COMMAND prokrustes-cli ${ARG_UNPARSED_ARGUMENTS}
                -o ${CMAKE_CURRENT_BINARY_DIR}/${name}.pdf)
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "${cli_environment}")
    if(ARG_EXPECT)
        set_tests_properties(${name} PROPERTIES PASS_REGULAR_EXPRESSION "${ARG_EXPECT}")
    endif()
    if(ARG_WILL_FAIL)
        set_tests_properties(${name} PROPERTIES WILL_FAIL TRUE)
    endif()
endfunction()
pk_add_vector_test(cli_poster_svg poster ${vector}/drawing.svg --columns 2
    EXPECT "2 .+ 2 = 4 sheets, vector, sharp at any size -> ")
set_tests_properties(cli_poster_svg PROPERTIES FAIL_REGULAR_EXPRESSION "warning|dpi")
pk_add_vector_test(cli_poster_svg_cmyk poster ${vector}/drawing.svg --columns 2 --cmyk
    EXPECT "2 .+ 2 = 4 sheets, vector, printed at 300 dpi -> ")
set_tests_properties(cli_poster_svg_cmyk PROPERTIES FAIL_REGULAR_EXPRESSION "warning")
pk_add_vector_test(cli_photo_svg_tones photo ${vector}/drawing.svg --gamma 1.2 --dpi 200
    EXPECT "on A4 landscape, vector, printed at 200 dpi -> ")
if(PK_WITH_QTPDF)
    pk_add_vector_test(cli_grid_pdf grid ${vector}/cards.pdf --cell 85x55mm --margin 5mm
                       --copies fill
        EXPECT "2 .+ 5 cells of 85 .+ 55 mm on A4 portrait: 2 photos, 10 copies each, on 2 sheets, vector -> ")
    # The card's two pages as its front and its back.
    pk_add_vector_test(cli_grid_pdf_backs grid ${vector}/cards.pdf --cell 85x55mm --margin 5mm
                       --copies fill --backs pairs
        EXPECT "1 photo, 10 copies each, on 1 sheet with backs \\(long edge\\), vector -> ")
    pk_add_vector_test(cli_photo_pdf_page photo "${vector}/cards.pdf#page=2"
        EXPECT "on A4 portrait, vector, sharp at any size -> ")
    # Rendered for a press: the cards print at the print resolution.
    pk_add_vector_test(cli_grid_pdf_cmyk grid ${vector}/cards.pdf --cell 85x55mm --margin 5mm
                       --cmyk
        EXPECT "on A4 portrait: 2 photos on 1 sheet, 300 dpi or finer -> ")
    pk_add_vector_test(cli_poster_pdf_first_page poster ${vector}/cards.pdf --columns 2
        EXPECT "note: .+cards.pdf has 2 pages; this prints the first")
    pk_add_vector_test(cli_rejects_missing_pdf_page photo "${vector}/cards.pdf#page=3" WILL_FAIL)
    # The card's two pages as a booklet: the covers outside, two blanks inside.
    pk_add_vector_test(cli_booklet_pdf booklet ${vector}/cards.pdf
        EXPECT "4 pages of .+ on A4 landscape: 1 sheet, both sides turned on the short edge, vector -> .+note: 2 blank pages go before the last page")
    # data/vector/cmyk.pdf paints in CMYK, grey and a spot colour only: in a CMYK PDF it
    # stays a page of vectors, beside a photo converted to CMYK (check_pdfx.cmake below).
    pk_add_vector_test(cli_grid_cmyk_pdf grid ${vector}/cmyk.pdf ${sample} --cmyk
                       --cell 80x60mm --bleed 2mm --registration-marks
        EXPECT "2 photos on 1 sheet")
endif()

# batch: -o ends in .pdf, so every sheet goes into that one file.
set(data ${CMAKE_CURRENT_SOURCE_DIR}/data)
pk_add_cli_test(cli_batch_builtin batch --preset a4-poster-3x3
    EXPECT "1 image with A4 poster 3.+3: 9 sheets in 1 PDF")
pk_add_cli_test(cli_batch_preset_file batch --preset ${data}/wall.json ${sample} ${sample}
    EXPECT "3 images with Wall: 1 sheet in 1 PDF")
# Captions name each file, a camera's photo with the day it was taken too.
pk_add_cli_test(cli_batch_text batch --preset ${data}/proofs.json ${data}/camera/dated.jpg
    EXPECT "2 images with Proofs: 1 sheet in 1 PDF")
pk_add_cli_test(cli_batch_reports_unreadable batch --preset a4-contact-sheet
                ${CMAKE_CURRENT_LIST_FILE}
    EXPECT "warning: .+CMakeLists.txt: .+1 image with A4 contact sheet: 1 sheet in 1 PDF")
pk_add_cli_test(cli_batch_dpi batch --preset a4-poster-3x3 --dpi 150
    EXPECT "1 image with A4 poster 3.+3: 9 sheets in 1 PDF")
pk_add_cli_test(cli_rejects_batch_dpi batch --preset a4-poster-3x3 --dpi 5000 WILL_FAIL)
pk_add_cli_test(cli_batch_soft batch --preset 10x15-cm-borderless --min-dpi 200
    EXPECT "warning: .+sample.png: Prints at [0-9]+ dpi, below 200 dpi: it will look soft.")
pk_add_cli_test(cli_batch_cmyk batch --preset a4-contact-sheet --cmyk
    EXPECT "1 image with A4 contact sheet: 1 sheet in 1 PDF")
pk_add_cli_test(cli_batch_ink batch --preset a4-contact-sheet --cmyk ${rich_black}
    EXPECT "warning: .+rich-black.jpg: Ink up to 400 %, over the limit of 330 %")
pk_add_cli_test(cli_batch_reduce_ink batch --preset a4-contact-sheet --cmyk --reduce-ink
                ${rich_black}
    EXPECT "note: .+rich-black.jpg: Its ink, up to 400 %, is reduced to the limit of 330 %.")
# Every image a page of one booklet; its sheets printed on both sides are two each.
pk_add_cli_test(cli_batch_booklet batch --preset a5-booklet-on-a4 ${sample} ${sample}
    EXPECT "3 images with A5 booklet on A4: 2 sheets in 1 PDF")
pk_add_cli_test(cli_rejects_unknown_preset batch --preset nonsense WILL_FAIL)
pk_add_cli_test(cli_rejects_batch_without_preset batch WILL_FAIL)
pk_add_cli_test(cli_rejects_paper_for_batch batch --preset a4-poster-3x3 --paper A3 WILL_FAIL)
pk_add_cli_test(cli_rejects_preset_for_poster poster --preset a4-poster-3x3 --columns 2 WILL_FAIL)
add_test(NAME cli_batch_job
    COMMAND prokrustes-cli batch --job ${data}/sample.pkjob
            -o ${CMAKE_CURRENT_BINARY_DIR}/cli_batch_job.pdf)
add_test(NAME cli_batch_folder
    COMMAND prokrustes-cli batch --preset 10x15-cm-borderless ${data} ${sample}
            -o ${CMAKE_CURRENT_BINARY_DIR}/cli_batch_folder --names "{n} {preset}")
add_test(NAME cli_presets COMMAND prokrustes-cli presets)
add_test(NAME cli_labels COMMAND prokrustes-cli labels)
set_tests_properties(cli_labels PROPERTIES
    ENVIRONMENT "${cli_environment}"
    PASS_REGULAR_EXPRESSION "a4-21-63.5x38.1mm +A4, 21 labels 63.5 .+ 38.1 mm \\(L7160, Herma 4677\\); also J8160, Herma 8632")
# A page with a 100 mm square, or 50 mm on small paper, to check the printer's scale.
add_test(NAME cli_calibration
    COMMAND prokrustes-cli calibration --paper A5
            -o ${CMAKE_CURRENT_BINARY_DIR}/cli_calibration.pdf)
add_test(NAME cli_calibration_small
    COMMAND prokrustes-cli calibration --paper 10x15cm
            -o ${CMAKE_CURRENT_BINARY_DIR}/cli_calibration_small.pdf)
add_test(NAME cli_rejects_calibration_image COMMAND prokrustes-cli calibration ${sample})
add_test(NAME cli_rejects_calibration_margin COMMAND prokrustes-cli calibration --margin 5mm)
set_tests_properties(cli_calibration cli_calibration_small cli_rejects_calibration_image
                     cli_rejects_calibration_margin PROPERTIES ENVIRONMENT "${cli_environment}")
set_tests_properties(cli_calibration PROPERTIES
    PASS_REGULAR_EXPRESSION "100 .+ 100 mm square on A5 -> ")
set_tests_properties(cli_calibration_small PROPERTIES
    PASS_REGULAR_EXPRESSION "50 .+ 50 mm square on 10x15cm -> ")
set_tests_properties(cli_rejects_calibration_image cli_rejects_calibration_margin PROPERTIES
    WILL_FAIL TRUE)
set_tests_properties(cli_batch_job cli_batch_folder cli_presets PROPERTIES
    ENVIRONMENT "${cli_environment}")
set_tests_properties(cli_batch_job PROPERTIES
    PASS_REGULAR_EXPRESSION "2 images with photo: 2 sheets in 1 PDF")
set_tests_properties(cli_batch_folder PROPERTIES
    PASS_REGULAR_EXPRESSION "2 images with 10.+15 cm borderless: 2 sheets in 2 PDFs")
set_tests_properties(cli_presets PROPERTIES
    PASS_REGULAR_EXPRESSION "a4-poster-3x3 +A4 poster 3.+3 \\(poster, built in\\)")

# The qpdf tool checks the structure of PDFs the CLI tests wrote, page boxes included.
find_program(QPDF_EXECUTABLE qpdf)
if(QPDF_EXECUTABLE)
    foreach(source cli_photo_bleed cli_poster_bleed cli_grid_cell cli_grid_backs
                   cli_contact_folder cli_batch_builtin cli_batch_job cli_calibration
                   cli_booklet_signatures cli_booklet_octavo_right cli_grid_data)
        set_tests_properties(${source} PROPERTIES FIXTURES_SETUP ${source}_pdf)
        add_test(NAME pdf_check_${source}
            COMMAND ${QPDF_EXECUTABLE} --check ${CMAKE_CURRENT_BINARY_DIR}/${source}.pdf)
        set_tests_properties(pdf_check_${source} PROPERTIES
            FIXTURES_REQUIRED ${source}_pdf
            PASS_REGULAR_EXPRESSION "No syntax or stream encoding errors")
    endforeach()
    # Seven copies of two images need two sheets of ten.
    set_tests_properties(cli_grid_copies PROPERTIES FIXTURES_SETUP cli_grid_copies_pdf)
    add_test(NAME pdf_pages_cli_grid_copies
        COMMAND ${QPDF_EXECUTABLE} --show-npages ${CMAKE_CURRENT_BINARY_DIR}/cli_grid_copies.pdf)
    set_tests_properties(pdf_pages_cli_grid_copies PROPERTIES
        FIXTURES_REQUIRED cli_grid_copies_pdf
        PASS_REGULAR_EXPRESSION "^2[\r\n]")
    if(PK_WITH_QTPDF)
        # A sheet of each page of the PDF.
        set_tests_properties(cli_grid_pdf PROPERTIES FIXTURES_SETUP cli_grid_pdf_pdf)
        add_test(NAME pdf_pages_cli_grid_pdf
            COMMAND ${QPDF_EXECUTABLE} --show-npages ${CMAKE_CURRENT_BINARY_DIR}/cli_grid_pdf.pdf)
        set_tests_properties(pdf_pages_cli_grid_pdf PROPERTIES
            FIXTURES_REQUIRED cli_grid_pdf_pdf
            PASS_REGULAR_EXPRESSION "^2[\r\n]")
    endif()
    # Drawings stay vectors: an SVG drawn by Qt SVG, pages of a PDF as form XObjects.
    set(vector_outputs cli_poster_svg)
    if(PK_WITH_QTPDF)
        list(APPEND vector_outputs cli_grid_pdf cli_grid_pdf_backs cli_photo_pdf_page)
    endif()
    foreach(source IN LISTS vector_outputs)
        set_tests_properties(${source} PROPERTIES FIXTURES_SETUP ${source}_pdf)
        add_test(NAME pdf_check_${source}
            COMMAND ${QPDF_EXECUTABLE} --check ${CMAKE_CURRENT_BINARY_DIR}/${source}.pdf)
        set_tests_properties(pdf_check_${source} PROPERTIES
            FIXTURES_REQUIRED ${source}_pdf
            PASS_REGULAR_EXPRESSION "No syntax or stream encoding errors")
    endforeach()
    # A sheet of cards and its back; the fixture is the one of the check above.
    add_test(NAME pdf_pages_cli_grid_backs
        COMMAND ${QPDF_EXECUTABLE} --show-npages ${CMAKE_CURRENT_BINARY_DIR}/cli_grid_backs.pdf)
    set_tests_properties(pdf_pages_cli_grid_backs PROPERTIES
        FIXTURES_REQUIRED cli_grid_backs_pdf
        PASS_REGULAR_EXPRESSION "^2[\r\n]")
    # Two sheets of a booklet and their backs.
    set_tests_properties(cli_booklet PROPERTIES FIXTURES_SETUP cli_booklet_pdf)
    add_test(NAME pdf_pages_cli_booklet
        COMMAND ${QPDF_EXECUTABLE} --show-npages ${CMAKE_CURRENT_BINARY_DIR}/cli_booklet.pdf)
    set_tests_properties(pdf_pages_cli_booklet PROPERTIES
        FIXTURES_REQUIRED cli_booklet_pdf
        PASS_REGULAR_EXPRESSION "^4[\r\n]")
    # A quarto's one sheet and its back.
    set_tests_properties(cli_booklet_quarto PROPERTIES FIXTURES_SETUP cli_booklet_quarto_pdf)
    add_test(NAME pdf_pages_cli_booklet_quarto
        COMMAND ${QPDF_EXECUTABLE} --show-npages ${CMAKE_CURRENT_BINARY_DIR}/cli_booklet_quarto.pdf)
    set_tests_properties(pdf_pages_cli_booklet_quarto PROPERTIES
        FIXTURES_REQUIRED cli_booklet_quarto_pdf
        PASS_REGULAR_EXPRESSION "^2[\r\n]")
    # --sheets writes those sheets alone.
    set_tests_properties(cli_poster_sheets PROPERTIES FIXTURES_SETUP cli_poster_sheets_pdf)
    add_test(NAME pdf_pages_cli_poster_sheets
        COMMAND ${QPDF_EXECUTABLE} --show-npages ${CMAKE_CURRENT_BINARY_DIR}/cli_poster_sheets.pdf)
    set_tests_properties(pdf_pages_cli_poster_sheets PROPERTIES
        FIXTURES_REQUIRED cli_poster_sheets_pdf
        PASS_REGULAR_EXPRESSION "^2[\r\n]")

    # The captions are text a PDF reader finds: the names, and the day the camera took its
    # photo.
    find_program(PDFTOTEXT_EXECUTABLE pdftotext)
    if(PDFTOTEXT_EXECUTABLE)
        set_tests_properties(cli_batch_text PROPERTIES FIXTURES_SETUP cli_batch_text_pdf)
        add_test(NAME pdf_text_cli_batch_text
            COMMAND ${PDFTOTEXT_EXECUTABLE} ${CMAKE_CURRENT_BINARY_DIR}/cli_batch_text.pdf -)
        set_tests_properties(pdf_text_cli_batch_text PROPERTIES
            FIXTURES_REQUIRED cli_batch_text_pdf
            PASS_REGULAR_EXPRESSION "dated.jpg, [^\n]*2026")
        # The fields: each row's values and the cards' numbers.
        set_tests_properties(cli_photo_data PROPERTIES FIXTURES_SETUP cli_photo_data_pdf)
        add_test(NAME pdf_text_cli_grid_data
            COMMAND ${PDFTOTEXT_EXECUTABLE} ${CMAKE_CURRENT_BINARY_DIR}/cli_grid_data.pdf -)
        set_tests_properties(pdf_text_cli_grid_data PROPERTIES
            FIXTURES_REQUIRED cli_grid_data_pdf
            PASS_REGULAR_EXPRESSION "Nováková.*Tiskárna .U Prokrusta..*No. 012")
        add_test(NAME pdf_text_cli_photo_data
            COMMAND ${PDFTOTEXT_EXECUTABLE} ${CMAKE_CURRENT_BINARY_DIR}/cli_photo_data.pdf -)
        set_tests_properties(pdf_text_cli_photo_data PROPERTIES
            FIXTURES_REQUIRED cli_photo_data_pdf
            PASS_REGULAR_EXPRESSION "Grace Hopper.*Bronze prize, No. 2026003")
    endif()
    # Qt embeds the fonts of the fields.
    find_program(PDFFONTS_EXECUTABLE pdffonts)
    if(PDFFONTS_EXECUTABLE)
        add_test(NAME pdf_fonts_cli_grid_data
            COMMAND ${PDFFONTS_EXECUTABLE} ${CMAKE_CURRENT_BINARY_DIR}/cli_grid_data.pdf)
        set_tests_properties(pdf_fonts_cli_grid_data PROPERTIES
            FIXTURES_REQUIRED cli_grid_data_pdf
            PASS_REGULAR_EXPRESSION "TrueType +[^ ]+ +yes "
            FAIL_REGULAR_EXPRESSION "TrueType +[^ ]+ +no ")
    endif()

    # CMYK PDFs: PDF/X-4 as far as qpdf, pdfimages and Ghostscript can tell.
    find_program(PDFIMAGES_EXECUTABLE pdfimages)
    find_program(GHOSTSCRIPT_EXECUTABLE NAMES gs gswin64c)
    set(pdfx_outputs cli_grid_cmyk cli_grid_text_cmyk cli_poster_profile cli_photo_profile_file
                     cli_batch_cmyk cli_grid_reduce_ink)
    if(PK_WITH_QTPDF)
        list(APPEND pdfx_outputs cli_grid_cmyk_pdf)
    endif()
    foreach(source IN LISTS pdfx_outputs)
        set(marks OFF)
        if(source MATCHES "grid|photo")
            set(marks ON)
        endif()
        set(forms OFF)
        if(source STREQUAL "cli_grid_cmyk_pdf" AND PK_WITH_QPDF)
            set(forms ON)
        endif()
        set_tests_properties(${source} PROPERTIES FIXTURES_SETUP ${source}_pdfx)
        add_test(NAME pdfx_check_${source}
            COMMAND ${CMAKE_COMMAND} -DPDF=${CMAKE_CURRENT_BINARY_DIR}/${source}.pdf
                    -DQPDF=${QPDF_EXECUTABLE} -DPDFIMAGES=${PDFIMAGES_EXECUTABLE}
                    -DGHOSTSCRIPT=${GHOSTSCRIPT_EXECUTABLE} -DMARKS=${marks} -DFORMS=${forms}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/check_pdfx.cmake)
        set_tests_properties(pdfx_check_${source} PROPERTIES FIXTURES_REQUIRED ${source}_pdfx)
    endforeach()
endif()

# Every version of the project needs its CHANGELOG.md section and AppStream release.
add_test(NAME release_notes
    COMMAND ${CMAKE_COMMAND} -DVERSION=${PROJECT_VERSION}
            -DCHANGELOG=${PROJECT_SOURCE_DIR}/CHANGELOG.md
            -DMETAINFO=${PROJECT_SOURCE_DIR}/packaging/linux/${PK_APP_ID}.metainfo.xml
            -P ${CMAKE_CURRENT_SOURCE_DIR}/check_release.cmake)
