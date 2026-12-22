# Turns design/tokens.json (the design system's single source) into a C++ header:
# every colour token for the light and dark themes, plus spacing, radii and sizes.
# Runs while configuring, so a design update only needs a rebuild.

function(_design_colour_to_argb value out_var)
    string(STRIP "${value}" value)
    if(value MATCHES "^#([0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f])$")
        set(${out_var} "0xFF${CMAKE_MATCH_1}" PARENT_SCOPE)
    elseif(value MATCHES "^rgba\\(([0-9]+), *([0-9]+), *([0-9]+), *0?\\.([0-9]+)\\)$")
        set(red "${CMAKE_MATCH_1}")
        set(green "${CMAKE_MATCH_2}")
        set(blue "${CMAKE_MATCH_3}")
        # Alpha as a fraction: pad its digits to three places, then scale to 0-255.
        set(frac "${CMAKE_MATCH_4}000")
        string(SUBSTRING "${frac}" 0 3 frac)
        string(REGEX REPLACE "^0+([0-9])" "\\1" frac "${frac}")
        math(EXPR alpha "(${frac} * 255 + 500) / 1000")
        math(EXPR argb "(${alpha} << 24) | (${red} << 16) | (${green} << 8) | ${blue}" OUTPUT_FORMAT HEXADECIMAL)
        set(${out_var} "${argb}" PARENT_SCOPE)
    else()
        message(FATAL_ERROR "design/tokens.json: cannot read colour '${value}'")
    endif()
endfunction()

function(generate_design_tokens tokens_file out_file)
    file(READ "${tokens_file}" json)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${tokens_file}")

    set(names "")
    set(light "")
    set(dark "")
    string(JSON count LENGTH "${json}" color tokens)
    math(EXPR last "${count} - 1")
    foreach(i RANGE ${last})
        string(JSON name GET "${json}" color tokens ${i} name)
        string(JSON kind TYPE "${json}" color tokens ${i} value)
        if(kind STREQUAL "OBJECT")
            string(JSON l GET "${json}" color tokens ${i} value light)
            string(JSON d GET "${json}" color tokens ${i} value dark)
        else()
            string(JSON l GET "${json}" color tokens ${i} value)
            set(d "${l}")
        endif()
        _design_colour_to_argb("${l}" l)
        _design_colour_to_argb("${d}" d)
        string(REPLACE "-" "_" id "${name}")
        string(APPEND names "    ${id},\n")
        string(APPEND light "    ${l}u, // ${name}\n")
        string(APPEND dark "    ${d}u, // ${name}\n")
    endforeach()

    set(sizes "")
    foreach(group spacing radius size)
        string(JSON n LENGTH "${json}" ${group} tokens)
        math(EXPR last "${n} - 1")
        foreach(i RANGE ${last})
            string(JSON name GET "${json}" ${group} tokens ${i} name)
            string(JSON value GET "${json}" ${group} tokens ${i} value)
            if(value MATCHES "^([0-9]+)px$")
                string(REPLACE "-" "_" id "${name}")
                string(APPEND sizes "inline constexpr int ${id} = ${CMAKE_MATCH_1};\n")
            endif()
        endforeach()
    endforeach()

    set(content "// Generated from design/tokens.json while configuring. Do not edit.
#pragma once

#include <cstdint>

namespace design
{
enum class Colour
{
${names}    count
};

inline constexpr std::uint32_t lightColours[] = {
${light}};

inline constexpr std::uint32_t darkColours[] = {
${dark}};

${sizes}} // namespace design
")
    file(CONFIGURE OUTPUT "${out_file}" CONTENT "${content}" @ONLY)
endfunction()
