# Message comment with "quotes", a back\slash and a snow man: ☃
#
#   indented line after a blank one
float32 SMALL=0.000001
float32 TINY=1e-9
float64 HUGE=1e20
float64 NEGATIVE=-2.5
bool FLAG=true
byte OCTET=255
char LETTER=65
string QUOTED=it's here

# Comment on a field with 'single' and "double" quotes
int32 type
int32 match
int32 loop  # trailing comment
float64[40] big_array
string[33] big_strings
parity_edge/Strings[2] nested_array
parity_edge/Strings[<=3] nested_bounded
string<=5[] bounded_strings
wstring wide
wstring[] wides
