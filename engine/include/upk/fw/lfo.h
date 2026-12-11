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
// Changed for Unofficial Peaks (particledots, 2026), from peaks/modulations/lfo.h:
// namespace upkfw and new include paths; members have start values; the random generator
// belongs to one plugin instance instead of being shared by the whole program.
//
// -----------------------------------------------------------------------------
//
// LFO.

#ifndef UPKFW_LFO_H_
#define UPKFW_LFO_H_

#include "upk/fw/stmlib.h"
#include "upk/fw/pattern_predictor.h"

#include "upk/fw/gate_processor.h"
#include "upk/fw/random.h"

namespace upkfw {

enum LfoShape {
  LFO_SHAPE_SINE,
  LFO_SHAPE_TRIANGLE,
  LFO_SHAPE_SQUARE,
  LFO_SHAPE_STEPS,
  LFO_SHAPE_NOISE,
  LFO_SHAPE_LAST
};

class Lfo {
 public:
  typedef int16_t (Lfo::*ComputeSampleFn)();
   
  Lfo() { }
  ~Lfo() { }
  
  void Init();
  void Process(const GateFlags* gate_flags, int16_t* out, size_t size);
  
  void Configure(uint16_t* parameter, ControlMode control_mode) {
    if (control_mode == CONTROL_MODE_HALF) {
      if (sync_) {
        set_shape_integer(parameter[0]);
        set_parameter(parameter[1] - 32768);
      } else {
        set_rate(parameter[0]);
        set_shape_parameter_preset(parameter[1]);
      }
      set_reset_phase(0);
      set_level(40960);
    } else {
      if (sync_) {
        set_level(parameter[0]);
        set_shape_integer(parameter[1]);
        set_parameter(parameter[2] - 32768);
        set_reset_phase(parameter[3] - 32768);
      } else {
        set_level(40960);
        set_rate(parameter[0]);
        set_shape_integer(parameter[1]);
        set_parameter(parameter[2] - 32768);
        set_reset_phase(parameter[3] - 32768);
      }
    }
  }
  
  void set_random(Random* random) { random_ = random; }

  inline void set_rate(uint16_t rate) {
    rate_ = rate;
  }
  
  inline void set_shape(LfoShape shape) {
    shape_ = shape;
  }

  inline void set_shape_integer(uint16_t value) {
    shape_ = static_cast<LfoShape>(value * LFO_SHAPE_LAST >> 16);
  }
  
  void set_shape_parameter_preset(uint16_t value);
  
  inline void set_parameter(int16_t parameter) {
    parameter_ = parameter;
  }
  
  inline void set_reset_phase(int16_t reset_phase) {
    reset_phase_ = static_cast<int32_t>(reset_phase) << 16;
  }
  
  inline void set_sync(bool sync) {
    if (!sync_ && sync) {
      pattern_predictor_.Init();
    }
    sync_ = sync;
  }
  
  inline void set_level(uint16_t level) {
    level_ = level >> 1;
  }
  
 private:
  int16_t ComputeSampleSine();
  int16_t ComputeSampleTriangle();
  int16_t ComputeSampleSquare();
  int16_t ComputeSampleSteps();
  int16_t ComputeSampleNoise();
   
  Random* random_ = nullptr;
  uint16_t rate_ = 0;
  LfoShape shape_ = LFO_SHAPE_SINE;
  int16_t parameter_ = 0;
  int32_t reset_phase_ = 0;
  int32_t level_ = 0;

  bool sync_ = false;
  uint32_t sync_counter_ = 0;
  PatternPredictor<32, 8> pattern_predictor_;
  
  uint32_t phase_ = 0;
  uint32_t phase_increment_ = 0;
  
  uint32_t period_ = 0;
  uint32_t end_of_attack_ = 0;
  uint32_t attack_factor_ = 0;
  uint32_t decay_factor_ = 0;
  int16_t previous_parameter_ = 0;
  
  int32_t value_ = 0;
  int32_t next_value_ = 0;
  
  static ComputeSampleFn compute_sample_fn_table_[];

  DISALLOW_COPY_AND_ASSIGN(Lfo);
};

}  // namespace upkfw

#endif  // UPKFW_LFO_H_
