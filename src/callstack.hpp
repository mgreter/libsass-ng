/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_CALLSTACK_HPP
#define SASS_CALLSTACK_HPP

// sass.hpp must go before all system headers
// to get the __EXTENSIONS__ fix on Solaris.
#include "capi_sass.hpp"

#include "backtrace.hpp"

namespace Sass {

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Utility class to add a frame onto a call-stack (RAII).
  // Cleans up automatically when object goes out of scope.
  // We assume this happens in well defined order, as
  // we do not check if we actually remove ourself!
  // ToDo: rename to callTrace
  class CallStackFrame {

  private:

    // The shared callStack
    BackTraces& backTraces;

    // The current stack frame
    BackTrace frame;

    // Are we invoked by `call`
    bool viaCall;

  public:

    // Create object and add frame to stack
    CallStackFrame(BackTraces& backTraces,
      const BackTrace& frame,
      bool viaCall = false) :
      backTraces(backTraces),
      frame(frame),
      viaCall(viaCall)
    {
      // Append frame to stack
      if (!viaCall) backTraces.push_back(frame);
    }

    // Only the guard that pushed the frame may pop it.
    CallStackFrame(const CallStackFrame&) = delete;
    CallStackFrame& operator=(const CallStackFrame&) = delete;

    // Remove frame from stack on destruction
    ~CallStackFrame()
    {
      // Pop frame from stack
      if (!viaCall) backTraces.pop_back();
    }

  };

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  class FnStackFrame {

  private:

    // The shared callStack
    Logger& logger;

    // Previous function expression
    FunctionExpression* previous;

  public:

    // Create object and add frame to stack
    FnStackFrame(Logger& logger,
      FunctionExpression* fn);

    // Only this guard may restore the previous function.
    FnStackFrame(const FnStackFrame&) = delete;
    FnStackFrame& operator=(const FnStackFrame&) = delete;

    // Remove frame from stack on destruction
    ~FnStackFrame();

  };

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}

#endif
