#include "conic.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

using biyos::test::cbf_fault;
using biyos::test::cbf_line;
using biyos::test::lines_of;

namespace
{

std::string head(std::string_view rest)
{
    return lines_of({"VER", "3", "OBJSENSE", "MIN"}) + std::string(rest);
}

std::string with_rows(std::string_view rest)
{
    return head(lines_of({"VAR", "2 1", "F 2", "CON", "2 1", "L+ 2"})) + std::string(rest);
}

}

TEST(CbfTest, Empty)
{
    EXPECT_EQ(cbf_fault(""), "bad file: file 't.cbf': has no VER");
}

TEST(CbfTest, NoSense)
{
    EXPECT_EQ(cbf_fault(lines_of({"VER", "3"})), "bad file: file 't.cbf': has no OBJSENSE");
}

TEST(CbfTest, NoVersion)
{
    EXPECT_EQ(cbf_fault(lines_of({"# c", "OBJSENSE", "MIN"})),
              cbf_line(2, "the file starts with OBJSENSE, not VER"));
}

TEST(CbfTest, NewVersion)
{
    EXPECT_EQ(cbf_fault(lines_of({"VER", "4"})),
              "unsupported: file 't.cbf' line 2: version 4 is newer than 3");
}

TEST(CbfTest, OldVersion)
{
    EXPECT_EQ(cbf_fault(lines_of({"VER", "0"})), cbf_line(2, "version 0 is below 1"));
}

TEST(CbfTest, UnknownKeyword)
{
    EXPECT_EQ(cbf_fault(head("OBJ\n")), cbf_line(5, "unknown keyword 'OBJ'"));
}

TEST(CbfTest, SharedLine)
{
    EXPECT_EQ(cbf_fault(head("VAR 1 1\n")), cbf_line(5, "the keyword VAR shares its line"));
}

TEST(CbfTest, Twice)
{
    EXPECT_EQ(cbf_fault(head("OBJSENSE\nMAX\n")), cbf_line(5, "OBJSENSE appears twice"));
}

TEST(CbfTest, Order)
{
    EXPECT_EQ(cbf_fault(with_rows("VAR\n0 0\n")), cbf_line(11, "VAR appears twice"));
    EXPECT_EQ(cbf_fault(head(lines_of({"CON", "0 0", "VAR", "0 0"}))),
              cbf_line(7, "VAR comes after CON"));
    EXPECT_EQ(cbf_fault(head(lines_of({"ACOORD", "0", "VAR", "0 0"}))),
              cbf_line(7, "VAR comes after ACOORD"));
    EXPECT_EQ(cbf_fault(lines_of({"VER", "3", "OBJSENSE", "MIN", "POWCONES", "0 0"})),
              cbf_line(5, "POWCONES comes after OBJSENSE"));
}

TEST(CbfTest, EndsInside)
{
    EXPECT_EQ(cbf_fault(head("VAR\n2 1\n")), cbf_line(6, "the file ends inside VAR"));
}

TEST(CbfTest, EmptyInside)
{
    EXPECT_EQ(cbf_fault(head("VAR\n\n2 1\n")), cbf_line(6, "an empty line inside VAR"));
}

TEST(CbfTest, CommentInside)
{
    EXPECT_EQ(cbf_fault(head("VAR\n# two\n2 1\n")), cbf_line(6, "a comment inside VAR"));
}

TEST(CbfTest, Width)
{
    EXPECT_EQ(cbf_fault(head("VAR\n2\n")), cbf_line(6, "the line holds 1 values, not 2"));
}

TEST(CbfTest, Sense)
{
    EXPECT_EQ(cbf_fault(lines_of({"VER", "3", "OBJSENSE", "min"})),
              cbf_line(4, "'min' is not MIN or MAX"));
}

TEST(CbfTest, Counts)
{
    EXPECT_EQ(cbf_fault(head("VAR\n-1 0\n")), cbf_line(6, "'-1' is not a count"));
    EXPECT_EQ(cbf_fault(head("VAR\nx 0\n")), cbf_line(6, "'x' is not an integer"));
    EXPECT_EQ(cbf_fault(lines_of({"VER", "3.0"})), cbf_line(2, "'3.0' is not an integer"));
    EXPECT_EQ(cbf_fault(lines_of({"VER", "+-3"})), cbf_line(2, "'+-3' is not an integer"));
    EXPECT_EQ(cbf_fault(lines_of({"VER", "+"})), cbf_line(2, "'+' is not an integer"));
}

TEST(CbfTest, Short)
{
    EXPECT_EQ(cbf_fault(head("VAR\n3 2\nF 3\nCON\n")),
              cbf_line(8, "'CON' comes before VAR is complete"));
    EXPECT_EQ(cbf_fault(lines_of({"VER", "3", "POWCONES", "2 2", "1", "0.5", "OBJSENSE", "MIN"})),
              cbf_line(7, "'OBJSENSE' comes before POWCONES is complete"));
}

TEST(CbfTest, UnknownCone)
{
    EXPECT_EQ(cbf_fault(head("VAR\n2 1\nL> 2\n")), cbf_line(7, "unknown cone 'L>'"));
    EXPECT_EQ(cbf_fault(head("VAR\n2 1\n@x:POW 2\n")), cbf_line(7, "unknown cone '@x:POW'"));
    EXPECT_EQ(cbf_fault(head("VAR\n2 1\n@0:POW 2\n")),
              cbf_line(7, "cone table 0 is not in POWCONES"));
}

TEST(CbfTest, ConeSizes)
{
    EXPECT_EQ(cbf_fault(head("VAR\n2 1\nF 0\n")), cbf_line(7, "a cone holds no member"));
    EXPECT_EQ(cbf_fault(head("VAR\n2 1\nF 3\n")),
              cbf_line(7, "the cones hold more members than the header says"));
    EXPECT_EQ(cbf_fault(head("VAR\n3 1\nF 2\n")), cbf_line(7, "the cones hold 2 members, not 3"));
}

TEST(CbfTest, ConeDimension)
{
    EXPECT_EQ(cbf_fault(head("VAR\n4 1\nEXP 4\n")), cbf_line(7, "cone 0: dimension 4 is not 3"));
}

TEST(CbfTest, Tables)
{
    const std::string start = lines_of({"VER", "3", "POWCONES"});
    EXPECT_EQ(cbf_fault(start + lines_of({"1 2", "2", "1.0", "-1.0"})),
              cbf_line(7, "parameter -1 is not positive"));
    EXPECT_EQ(cbf_fault(start + lines_of({"1 3", "2", "1.0", "1.0", "OBJSENSE", "MIN"})),
              cbf_line(7, "the cones hold 2 parameters, not 3"));
    EXPECT_EQ(cbf_fault(start + lines_of({"1 1", "2"})),
              cbf_line(5, "the cones hold more parameters than the header says"));
}

TEST(CbfTest, Indices)
{
    EXPECT_EQ(cbf_fault(with_rows("ACOORD\n1\n2 0 1.0\n")), cbf_line(13, "row 2 is not below 2"));
    EXPECT_EQ(cbf_fault(with_rows("ACOORD\n1\n0 2 1.0\n")),
              cbf_line(13, "variable 2 is not below 2"));
    EXPECT_EQ(cbf_fault(with_rows("OBJACOORD\n1\n5 1.0\n")),
              cbf_line(13, "variable 5 is not below 2"));
    EXPECT_EQ(cbf_fault(with_rows("INT\n1\n2\n")), cbf_line(13, "variable 2 is not below 2"));
}

TEST(CbfTest, Repeats)
{
    EXPECT_EQ(cbf_fault(with_rows("ACOORD\n3\n1 1 1.0\n0 1 2.0\n1 1 3.0\n")),
              cbf_line(15, "repeats the coefficient at row 1 variable 1"));
    EXPECT_EQ(cbf_fault(with_rows("OBJACOORD\n2\n1 1.0\n1 2.0\n")),
              cbf_line(14, "repeats the coefficient of variable 1"));
    EXPECT_EQ(cbf_fault(with_rows("BCOORD\n2\n0 1.0\n0 2.0\n")),
              cbf_line(14, "repeats the coefficient of row 0"));
    EXPECT_EQ(cbf_fault(with_rows("INT\n2\n1\n1\n")), cbf_line(14, "variable 1 is listed twice"));
}

TEST(CbfTest, Numbers)
{
    EXPECT_EQ(cbf_fault(with_rows("BCOORD\n1\n0 one\n")), cbf_line(13, "'one' is not a number"));
    EXPECT_EQ(cbf_fault(with_rows("OBJBCOORD\n1e999\n")), cbf_line(12, "'1e999' is not a number"));
}

TEST(CbfTest, Semidefinite)
{
    EXPECT_EQ(cbf_fault(head("PSDVAR\n1\n2\n")),
              "unsupported: file 't.cbf' line 5: the semidefinite keyword PSDVAR is not read");
}
