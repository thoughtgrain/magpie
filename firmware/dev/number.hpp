// The numbers inside the C++ engines, in a table the page can change (dev/tweak.py). Only in the page's copy.
#pragma once
namespace magpie::dev { extern float number[]; }
#define DEV_NUMBER(i) (+::magpie::dev::number[i])
