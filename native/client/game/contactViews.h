// HUD events arrive in 100 ms batches. Keep each batch exactly once and release it at
// its world tick, with a deadline if the interpolation clock stalls after the match.
#pragma once

#include "base/base.h"

namespace cl::client {

template <class T>
class ContactViews {
 private:
  struct ContactViewsPending {
    T view;
    double deadline;
    double contact;
  };
  CL_FIELDS(ContactViewsPending, view, deadline, contact);

  const base::Array<base::Ref<ContactViewsPending>> pending{};

 public:
  base::Null<T> current = base::none;

  void push(T view, double now, base::Opt<double> contactArg = base::none) {
    const double contact = contactArg.has() ? *contactArg : view->tick;
    pending.push(base::make<ContactViewsPending>({.view = view, .deadline = now + 220, .contact = contact}));
  }

  void advance(double tick, double now, base::Fn<void(T view)> observe) {
    while (base::truthy(pending.length())) {
      const auto next = pending[0];
      if (next->contact > tick && next->deadline > now && current) break;
      pending.shift();
      current = next->view;
      observe(next->view);
    }
  }
};

}  // namespace cl::client
