# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# Checks that a PDF is a CMYK PDF/X-4 as Prokrustes writes it; see
# docs/adr/0003-colour-management.md. No free tool validates PDF/X, so this checks what can
# be checked:
#
#   cmake -DPDF=<file> -DQPDF=<qpdf> [-DPDFIMAGES=<pdfimages>] [-DGHOSTSCRIPT=<gs>]
#         [-DMARKS=ON] [-DFORMS=ON] -P check_pdfx.cmake
#
# qpdf: a sound file, PDF 1.6, a GTS_PDFX output intent with its profile, the PDF/X-4 key in
# the XMP metadata, a TrimBox on every page and no DeviceRGB; with MARKS, marks in
# registration colour; with FORMS, form XObjects, as PDF pages that pass into CMYK as they
# are become (render/pdf_cmyk.h). pdfimages: every picture CMYK. Ghostscript: CMYK on every
# page, all four inks where there are marks.
cmake_minimum_required(VERSION 3.25)

set(errors "")
macro(problem text)
    string(APPEND errors "  ${text}\n")
endmacro()

if(NOT EXISTS "${PDF}")
    message(FATAL_ERROR "There is no ${PDF}.")
endif()

execute_process(COMMAND "${QPDF}" --check "${PDF}" OUTPUT_VARIABLE out ERROR_VARIABLE out)
if(NOT out MATCHES "No syntax or stream encoding errors")
    problem("qpdf --check:\n${out}")
endif()

# Uncompressed, so the content streams can be searched.
get_filename_component(name "${PDF}" NAME_WE)
get_filename_component(folder "${PDF}" DIRECTORY)
set(qdf "${folder}/${name}.qdf")
execute_process(COMMAND "${QPDF}" --qdf --object-streams=disable "${PDF}" "${qdf}"
                RESULT_VARIABLE result)
# qpdf exits with 3 for warnings it could recover from.
if(NOT result EQUAL 0)
    problem("qpdf --qdf failed with ${result}")
endif()

file(STRINGS "${qdf}" header LIMIT_COUNT 1)
if(NOT header MATCHES "^%PDF-1\\.6")
    problem("the version is not PDF 1.6: ${header}")
endif()

# count(<variable> <regex>): the lines of the uncompressed file that match.
function(count variable regex)
    file(STRINGS "${qdf}" lines REGEX "${regex}")
    # A "[" would make CMake treat the semicolons between lines as part of one item.
    string(REPLACE "[" "(" lines "${lines}")
    string(REPLACE "]" ")" lines "${lines}")
    list(LENGTH lines n)
    set(${variable} ${n} PARENT_SCOPE)
endfunction()

count(n "/S /GTS_PDFX")
if(n EQUAL 0)
    problem("no PDF/X output intent")
endif()
count(n "/DestOutputProfile [0-9]+ 0 R")
if(n EQUAL 0)
    problem("the output intent has no profile")
endif()
count(n "pdfxid:GTS_PDFXVersion=\"PDF/X-4\"")
if(n EQUAL 0)
    problem("the XMP metadata does not say PDF/X-4")
endif()
count(n "DeviceRGB")
if(NOT n EQUAL 0)
    problem("DeviceRGB appears ${n} times")
endif()
count(pages "/Type /Page$")
count(trims "/TrimBox \\[")
if(pages EQUAL 0 OR NOT trims EQUAL pages)
    problem("${trims} TrimBoxes on ${pages} pages")
endif()
if(FORMS)
    count(n "/Subtype /Form")
    if(n EQUAL 0)
        problem("no form XObjects: the PDF pages were rendered")
    endif()
endif()
if(MARKS)
    count(n "^1 1 1 1 SCN$")
    if(n EQUAL 0)
        problem("no marks in registration colour")
    endif()
endif()

if(PDFIMAGES)
    execute_process(COMMAND "${PDFIMAGES}" -list "${PDF}" OUTPUT_VARIABLE out)
    string(REPLACE "\n" ";" lines "${out}")
    set(images 0)
    foreach(line IN LISTS lines)
        # page num type width height color ...
        if(line MATCHES "^ *[0-9]+ +[0-9]+ +image +[0-9]+ +[0-9]+ +([a-z]+)")
            math(EXPR images "${images} + 1")
            if(NOT CMAKE_MATCH_1 STREQUAL "cmyk")
                problem("a picture is ${CMAKE_MATCH_1}: ${line}")
            endif()
        endif()
    endforeach()
    if(images EQUAL 0)
        problem("pdfimages found no pictures")
    endif()
endif()

if(GHOSTSCRIPT)
    execute_process(COMMAND "${GHOSTSCRIPT}" -q -dNOPAUSE -dBATCH -sDEVICE=inkcov
                            -sOutputFile=- "${PDF}"
                    OUTPUT_VARIABLE out RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        problem("Ghostscript failed with ${result}")
    endif()
    string(REPLACE "\n" ";" lines "${out}")
    foreach(line IN LISTS lines)
        if(line MATCHES "^ *([0-9.]+) +([0-9.]+) +([0-9.]+) +([0-9.]+) +CMYK OK")
            if(MARKS)
                foreach(ink 1 2 3 4)
                    if(CMAKE_MATCH_${ink} STREQUAL "0.00000")
                        problem("a page lacks ink ${ink}: ${line}")
                    endif()
                endforeach()
            endif()
        elseif(NOT line STREQUAL "")
            problem("Ghostscript: ${line}")
        endif()
    endforeach()
endif()

if(errors)
    message(FATAL_ERROR "${PDF} is no CMYK PDF/X-4:\n${errors}")
endif()
message(STATUS "${PDF}: CMYK PDF/X-4, ${pages} pages")
