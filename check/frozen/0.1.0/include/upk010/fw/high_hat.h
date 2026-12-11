// Copyright 2013 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
// 
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// Changed for Unofficial Peaks (particledots, 2026), from peaks/drums/high_hat.h:
// namespace upkfw010 and new include paths; members have start values; the random generator
// belongs to one plugin instance instead of being shared by the whole program.
//
// -----------------------------------------------------------------------------
//
// 808-style HH.
 
#ifndef UPKFW010_DRUMS_HIGH_HAT_H_
#define UPKFW010_DRUMS_HIGH_HAT_H_

#include "upk010/fw/stmlib.h"

#include "upk010/fw/svf.h"
#include "upk010/fw/excitation.h"

#include "upk010/fw/gate_processor.h"

namespace upkfw010 {

class HighHat {
 public:
  HighHat() { }
  ~HighHat() { }

  void Init();
  void Process(const GateFlags* gate_flags, int16_t* out, size_t size);
  void Configure(uint16_t* /*parameter*/, ControlMode /*control_mode*/) { }
  
 private:
  Svf noise_;
  Svf vca_coloration_;
  Excitation vca_envelope_;
  
  uint32_t phase_[6] = {};

  DISALLOW_COPY_AND_ASSIGN(HighHat);
};

}  // namespace upkfw010

#endif  // UPKFW010_DRUMS_HIGH_HAT_H_
