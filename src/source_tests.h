#ifndef CYCAMORE_SRC_SOURCE_TESTS_H_
#define CYCAMORE_SRC_SOURCE_TESTS_H_
#include "source.h"

#include <gtest/gtest.h>

#include <boost/shared_ptr.hpp>

#include "agent_tests.h"
#include "context.h"
#include "exchange_context.h"
#include "facility_tests.h"
#include "material.h"

namespace cycamore {

class SourceTest : public ::testing::Test {
 public:
  cyclus::TestContext tc;
  TestFacility* trader;
  cycamore::Source* src_facility;
  std::string commod, recipe_name, package_name, tu_name;
  double capacity, cost;
  cyclus::Composition::Ptr recipe;
  cyclus::Package::Ptr package;
  cyclus::TransportUnit::Ptr tu;

  virtual void SetUp();
  virtual void TearDown();
  void InitParameters();
  void SetUpSource();

  std::string outrecipe(cycamore::Source* s) { return s->outrecipe; }
  std::string outcommod(cycamore::Source* s) { return s->outcommod; }
  double throughput(cycamore::Source* s) { return s->throughput; }

  void outrecipe(cycamore::Source* s, std::string recipe) {
    s->outrecipe = recipe;
  }
  void outcommod(cycamore::Source* s, std::string commod) {
    s->outcommod = commod;
  }
  void throughput(cycamore::Source* s, double val) { s->throughput = val; }
  void inventory_size(cycamore::Source* s, double val) {
    s->inventory_size = val;
  }
  void incremental_production(cycamore::Source* s, bool val) {
    s->incremental_production = val;
  }
  bool incremental_production(cycamore::Source* s) {
    return s->incremental_production;
  }
  double inventory_quantity(cycamore::Source* s) {
    return s->inventory.quantity();
  }
  void remove_inventory(cycamore::Source* s, double qty) {
    s->inventory.Pop(qty);
  }

  // NOTE: The getter/setter names are a bit confusing here, but sometimes
  // it's `get_xyz` instead of just `xyz` because of conflicts with the actual
  // variable name in the cycpp.h file.
  void unit_cost(cycamore::Source* s, double val) {
    s->set_unit_cost(val); 
  }

  double unit_cost(cycamore::Source* s) {
    return s->get_unit_cost(); 
  }

  void unit_cost_mod(cycamore::Source* s, double val) {
    s->set_unit_cost_mod(val); 
  }

  boost::shared_ptr<cyclus::ExchangeContext<cyclus::Material> > GetContext(
      int nreqs, std::string commodity);
};

} // namespace cycamore

#endif  // CYCAMORE_SRC_SOURCE_TESTS_H_
