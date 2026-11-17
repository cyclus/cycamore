#include "source_tests.h"

#include <algorithm>

#include <gtest/gtest.h>

#include <sstream>

#include "cyc_limits.h"
#include "resource_helpers.h"
#include "test_context.h"

namespace cycamore {

void SourceTest::SetUp() {
  src_facility = new cycamore::Source(tc.get());
  trader = tc.trader();
  InitParameters();
  SetUpSource();
  src_facility->Build(NULL);
}

void SourceTest::TearDown() {
  delete src_facility;
}

void SourceTest::InitParameters() {
  commod = "commod";
  recipe_name = "recipe";
  package_name = "testpackage";
  tu_name = "testtu";
  cost = 13;  // this and the capacity are set arbitrarily
  capacity = 5;

  recipe = cyclus::Composition::CreateFromAtom(cyclus::CompMap());
  tc.get()->AddRecipe(recipe_name, recipe);
}

void SourceTest::SetUpSource() {
  outcommod(src_facility, commod);
  outrecipe(src_facility, recipe_name);
  throughput(src_facility, capacity);
  unit_cost(src_facility, cost);
}

TEST_F(SourceTest, Clone) {
  cyclus::Context* ctx = tc.get();
  cycamore::Source* cloned_fac = dynamic_cast<cycamore::Source*>
                                         (src_facility->Clone());

  EXPECT_EQ(outcommod(src_facility),  outcommod(cloned_fac));
  EXPECT_EQ(throughput(src_facility), throughput(cloned_fac));
  EXPECT_EQ(outrecipe(src_facility),  outrecipe(cloned_fac));
  EXPECT_EQ(unit_cost(src_facility),  unit_cost(cloned_fac));

  delete cloned_fac;
}

TEST_F(SourceTest, Print) {
  EXPECT_NO_THROW(std::string s = src_facility->str());
}

TEST_F(SourceTest, DefaultProductionCreatesInventoryAtBuild) {
  cycamore::Source source(tc.get());
  inventory_size(&source, 12);
  throughput(&source, 5);

  EXPECT_FALSE(incremental_production(&source));
  source.Build(NULL);
  EXPECT_DOUBLE_EQ(12, inventory_quantity(&source));
  source.Tick();
  EXPECT_DOUBLE_EQ(12, inventory_quantity(&source));
}

TEST_F(SourceTest, IncrementalProductionAccumulatesUpToInventorySize) {
  cycamore::Source source(tc.get());
  inventory_size(&source, 12);
  throughput(&source, 5);
  incremental_production(&source, true);

  source.Build(NULL);
  EXPECT_DOUBLE_EQ(0, inventory_quantity(&source));
  source.Tick();
  EXPECT_DOUBLE_EQ(5, inventory_quantity(&source));
  source.Tick();
  EXPECT_DOUBLE_EQ(10, inventory_quantity(&source));
  source.Tick();
  EXPECT_DOUBLE_EQ(12, inventory_quantity(&source));
  source.Tick();
  EXPECT_DOUBLE_EQ(12, inventory_quantity(&source));
}

TEST_F(SourceTest, ClonePreservesIncrementalProduction) {
  incremental_production(src_facility, true);
  cycamore::Source* clone = dynamic_cast<cycamore::Source*>(src_facility->Clone());
  ASSERT_TRUE(clone != NULL);
  EXPECT_TRUE(incremental_production(clone));
  delete clone;
}

TEST_F(SourceTest, IncrementalProductionLimitIncludesSuppliedMaterial) {
  cycamore::Source source(tc.get());
  inventory_size(&source, 7);
  throughput(&source, 5);
  incremental_production(&source, true);
  source.Build(NULL);

  source.Tick();
  remove_inventory(&source, 5);
  source.Tick();
  EXPECT_DOUBLE_EQ(2, inventory_quantity(&source));
  remove_inventory(&source, 2);
  source.Tick();
  EXPECT_DOUBLE_EQ(0, inventory_quantity(&source));
}

TEST_F(SourceTest, IncrementalProductionInput) {
  std::string config =
    "<outcommod>commod</outcommod>"
    "<inventory_size>12</inventory_size>"
    "<throughput>5</throughput>"
    "<incremental_production>true</incremental_production>";
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Source"), config, 3);
  sim.AddSink("commod").Finalize();

  EXPECT_NO_THROW(sim.Run());
  cyclus::QueryResult transactions = sim.db().Query("Transactions", NULL);
  EXPECT_EQ(3, transactions.rows.size());
}

TEST_F(SourceTest, AddBids) {
  using cyclus::Bid;
  using cyclus::BidPortfolio;
  using cyclus::CapacityConstraint;
  using cyclus::ExchangeContext;
  using cyclus::Material;

  int nreqs = 5;

  boost::shared_ptr< ExchangeContext<Material> >
      ec = GetContext(nreqs, commod);

  src_facility->EnterNotify();

  std::set<BidPortfolio<Material>::Ptr> ports =
      src_facility->GetMatlBids(ec.get()->commod_requests);

  ASSERT_TRUE(ports.size() > 0);
  EXPECT_EQ(ports.size(), 1);

  BidPortfolio<Material>::Ptr port = *ports.begin();
  EXPECT_EQ(port->bidder(), src_facility);
  EXPECT_EQ(port->bids().size(), nreqs);
  for (auto bid : port->bids()) {
    EXPECT_DOUBLE_EQ(unit_cost(src_facility), bid->unit_cost());
  }

  const std::set< CapacityConstraint<Material> >& constrs = port->constraints();
  ASSERT_TRUE(constrs.size() > 0);
  EXPECT_EQ(constrs.size(), 1);
  EXPECT_EQ(*constrs.begin(), CapacityConstraint<Material>(capacity));
}

TEST_F(SourceTest, UnitCostXML) {
  const double test_throughput = 1.0;
  const double expected_unit_cost = 7.0;
  const int sim_dur = 1;
  std::stringstream config;
  config << "<outcommod>" << commod << "</outcommod>"
         << "<throughput>" << test_throughput << "</throughput>"
         << "<unit_cost>" << expected_unit_cost << "</unit_cost>";
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Source"), config.str(),
                      sim_dur);
  sim.AddSink(commod).Finalize();

  int id = sim.Run();
  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("SenderId", "==", id));
  cyclus::QueryResult qr = sim.db().Query("Transactions", &conds);
  ASSERT_EQ(1, qr.rows.size());
  EXPECT_DOUBLE_EQ(expected_unit_cost, qr.GetVal<double>("UnitCost", 0));
}

TEST_F(SourceTest, Response) {
  using cyclus::Bid;
  using cyclus::Material;
  using cyclus::Request;
  using cyclus::Trade;
  using test_helpers::get_mat;

  std::vector< Trade<Material> > trades;
  std::vector<std::pair<Trade<Material>,
                        Material::Ptr> > responses;

  // Null response
  EXPECT_NO_THROW(src_facility->GetMatlTrades(trades, responses));
  EXPECT_EQ(responses.size(), 0);

  // Use the source's configured bid cost.
  double qty = capacity / 3;
  Request<Material>* request =
      Request<Material>::Create(get_mat(), trader, commod);
  Bid<Material>* bid =
      Bid<Material>::Create(request, get_mat(), src_facility, false,
                            unit_cost(src_facility));

  Trade<Material> trade(request, bid, qty);
  trades.push_back(trade);

  // 1 trade
  src_facility->GetMatlTrades(trades, responses);
  ASSERT_EQ(responses.size(), 1);
  auto& returned_trade = responses[0].first;
  EXPECT_EQ(responses[0].second->quantity(), qty);
  EXPECT_EQ(responses[0].second->comp(), recipe);
  EXPECT_DOUBLE_EQ(unit_cost(src_facility), returned_trade.bid->unit_cost());

  // 2 trades, total qty = capacity
  trades.push_back(trade);
  responses.clear();
  EXPECT_NO_THROW(src_facility->GetMatlTrades(trades, responses));
  EXPECT_EQ(responses.size(), 2);

  // reset!
  src_facility->Tick();

  delete request;
  delete bid;
}

TEST_F(SourceTest, PositionInitialize) {
  std::string config =
    "<outcommod>spent_fuel</outcommod>"
  ;
  int simdur = 3;
  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Source"), config, simdur);
  int id = sim.Run();

  cyclus::QueryResult qr = sim.db().Query("AgentPosition", NULL);
  EXPECT_EQ(qr.GetVal<double>("Latitude"), 0.0);
  EXPECT_EQ(qr.GetVal<double>("Longitude"), 0.0);

}

TEST_F(SourceTest, Longitude) {
  std::string config =
    "<outcommod>spent_fuel</outcommod>"
    "<latitude>-0.01</latitude>"
    "<longitude>0.01</longitude>"
  ;
  int simdur = 3;
  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Source"), config, simdur);
  int id = sim.Run();

  cyclus::QueryResult qr = sim.db().Query("AgentPosition", NULL);
  EXPECT_EQ(qr.GetVal<double>("Latitude"), -0.01);
  EXPECT_EQ(qr.GetVal<double>("Longitude"), 0.01);

}

TEST_F(SourceTest, Package) {
  using cyclus::QueryResult;
  using cyclus::Cond;

  std::string config =
    "<outcommod>commod</outcommod>"
    "<outrecipe>recipe</outrecipe>"
    "<package>testpackage</package>"
    "<throughput>5</throughput>";

  int simdur = 3;
  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Source"), config, simdur);
  
  sim.context()->AddRecipe(recipe_name, recipe);
  sim.context()->AddPackage(package_name, 3, 4, "first");
  package = sim.context()->GetPackage(package_name);
  
  sim.AddSink("commod").Finalize();

  EXPECT_NO_THROW(sim.Run());

  QueryResult qr_tr = sim.db().Query("Transactions", NULL);
  EXPECT_EQ(qr_tr.rows.size(), 3);
  
  std::vector<Cond> conds;
  conds.push_back(Cond("PackageName", "==", package->name()));
  QueryResult qr_res = sim.db().Query("Resources", &conds);

  EXPECT_EQ(qr_res.rows.size(), 3); 
}

TEST_F(SourceTest, TransportUnit) {
  using cyclus::QueryResult;
  using cyclus::Cond;

  std::string config =
    "<outcommod>commod</outcommod>"
    "<outrecipe>recipe</outrecipe>"
    "<package>testpackage</package>"
    "<transport_unit>testtu</transport_unit>"
    "<throughput>10</throughput>";

  int simdur = 2;
  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Source"), config, simdur);
  
  sim.context()->AddRecipe(recipe_name, recipe);
  sim.context()->AddPackage(package_name, 3, 4, "equal");
  package = sim.context()->GetPackage(package_name);
  sim.context()->AddTransportUnit(tu_name, 2, 2);
  tu = sim.context()->GetTransportUnit(tu_name);
  
  sim.AddSink("commod").Finalize();

  EXPECT_NO_THROW(sim.Run());

  QueryResult qr_tr = sim.db().Query("Transactions", NULL);
  EXPECT_EQ(qr_tr.rows.size(), 4);
  
  std::vector<Cond> conds;
  conds.push_back(Cond("PackageName", "==", package->name()));
  QueryResult qr_res = sim.db().Query("Resources", &conds);

  EXPECT_EQ(qr_res.rows.size(), 4);

  QueryResult qr_allres = sim.db().Query("Resources", NULL);
}

boost::shared_ptr< cyclus::ExchangeContext<cyclus::Material> >
SourceTest::GetContext(int nreqs, std::string commod) {
  using cyclus::Material;
  using cyclus::Request;
  using cyclus::ExchangeContext;
  using test_helpers::get_mat;

  double qty = 3;
  boost::shared_ptr< ExchangeContext<Material> >
      ec(new ExchangeContext<Material>());
  for (int i = 0; i < nreqs; i++) {
    ec->AddRequest(Request<Material>::Create(get_mat(), trader, commod));
  }
  return ec;
}

TEST_F(SourceTest, TimeSeriesTests) {
  const std::string commodity = "commod";
  const double inventory_size = 8;
  const double source_throughput = 5;
  const double sink_throughput = 3;
  std::stringstream config;
  config << "<outcommod>" << commodity << "</outcommod>"
         << "<inventory_size>" << inventory_size << "</inventory_size>"
         << "<throughput>" << source_throughput << "</throughput>";
  int simdur = 3;
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Source"), config.str(),
                      simdur);
  // The source sells 3 kg in each of the first two steps. Its 5 kg throughput
  // controls the first two offers; the final offer is limited by inventory.
  sim.AddSink(commodity).capacity(sink_throughput).Finalize();
  int id = sim.Run();

  cyclus::QueryResult qr =
      sim.db().Query("TimeSeriessupply" + commodity, NULL);
  ASSERT_EQ(simdur, qr.rows.size());
  double inventory_remaining = inventory_size;
  for (int i = 0; i < simdur; ++i) {
    EXPECT_DOUBLE_EQ(std::min(source_throughput, inventory_remaining),
                     qr.GetVal<double>("Value", i));
    inventory_remaining -= sink_throughput;
  }
}

} // namespace cycamore

cyclus::Agent* SourceConstructor(cyclus::Context* ctx) {
  return new cycamore::Source(ctx);
}

// required to get functionality in cyclus agent unit tests library
#ifndef CYCLUS_AGENT_TESTS_CONNECTED
int ConnectAgentTests();
static int cyclus_agent_tests_connected = ConnectAgentTests();
#define CYCLUS_AGENT_TESTS_CONNECTED cyclus_agent_tests_connected
#endif  // CYCLUS_AGENT_TESTS_CONNECTED

INSTANTIATE_TEST_SUITE_P(SourceFac, FacilityTests, Values(&SourceConstructor));
INSTANTIATE_TEST_SUITE_P(SourceFac, AgentTests, Values(&SourceConstructor));
