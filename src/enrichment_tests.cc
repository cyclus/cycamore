#include <gtest/gtest.h>

#include <sstream>

#include <boost/make_shared.hpp>

#include "facility_tests.h"
#include "toolkit/mat_query.h"
#include "agent_tests.h"
#include "resource_helpers.h"
#include "infile_tree.h"
#include "env.h"

#include "enrichment_tests.h"

using cyclus::QueryResult;
using cyclus::Cond;
using cyclus::CompMap;
using cyclus::Material;
using pyne::nucname::id;

namespace cycamore {

namespace {
constexpr cyclus::Nuc kU235 = 922350000;
constexpr cyclus::Nuc kU238 = 922380000;
constexpr cyclus::Nuc kPu239 = 94239;  // ZAID form used by the converter test.
constexpr cyclus::Nuc kO16 = 80160000;

constexpr double kNaturalFeedAssay = 0.007;
constexpr double kHigherFeedAssay = 0.01;
constexpr double kLeuAssay = 0.04;
constexpr double kHeuAssay = 0.20;
constexpr double kTailsAssay = 0.003;

std::string DefaultEnrichmentConfig() {
  std::ostringstream config;
  config << "<feed_commod>natu</feed_commod>"
         << "<feed_recipe>natu1</feed_recipe>"
         << "<product_commod>enr_u</product_commod>"
         << "<tails_commod>tails</tails_commod>"
         << "<tails_assay>" << kTailsAssay << "</tails_assay>";
  return config.str();
}
}  // namespace

Composition::Ptr c_nou235() {
  CompMap m;
  m[kU238] = 1.0;
  return Composition::CreateFromMass(m);
};
Composition::Ptr c_natu1() {
  CompMap m;
  m[kU235] = kNaturalFeedAssay;
  m[kU238] = 1.0 - kNaturalFeedAssay;
  return Composition::CreateFromMass(m);
};
Composition::Ptr c_natu2() {
  CompMap m;
  m[kU235] = kHigherFeedAssay;
  m[kU238] = 1.0 - kHigherFeedAssay;
  return Composition::CreateFromMass(m);
};
Composition::Ptr c_leu() {
  CompMap m;
  m[kU235] = kLeuAssay;
  m[kU238] = 1.0 - kLeuAssay;
  return Composition::CreateFromMass(m);
};
Composition::Ptr c_heu() {
  CompMap m;
  m[kU235] = kHeuAssay;
  m[kU238] = 1.0 - kHeuAssay;
  return Composition::CreateFromMass(m);
};

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, RequestQty) {
  // this tests verifies that requests for input material are fulfilled
  // without providing any extra

  const double max_feed_inventory = 1.0;
  std::ostringstream config;
  config << DefaultEnrichmentConfig()
         << "<max_feed_inventory>" << max_feed_inventory
         << "</max_feed_inventory>";

  int simdur = 1;
  cyclus::MockSim sim(cyclus::AgentSpec
          (":cycamore:Enrichment"), config.str(), simdur);
  sim.AddRecipe("natu1", c_natu1());

  sim.AddSource("natu")
    .recipe("natu1")
    .Finalize();

  int id = sim.Run();

  std::vector<Cond> conds;
  conds.push_back(Cond("Commodity", "==", std::string("natu")));
  QueryResult qr = sim.db().Query("Transactions", &conds);
  Material::Ptr m = sim.GetMaterial(qr.GetVal<int>("ResourceId"));

  // Should be only one transaction into the EF,
  // and it should be exactly 1kg of natu
  EXPECT_EQ(1.0, qr.rows.size());
  EXPECT_NEAR(max_feed_inventory, m->quantity(), cyclus::CY_NEAR_ZERO) <<
    "matched trade provides the wrong quantity of material";
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, CheckSWUConstraint) {
  // Tests that request for enrichment that exceeds the SWU constraint
  // fulfilled only up to the available SWU.
  // Also confirms that initial_feed flag works.

  const double requested_product_kg = 10.0;
  const double initial_feed_kg = 1000.0;  // Enough feed for the full order.
  const double swu_capacity = 195.0;  // Enough SWU for about half the order.

  std::ostringstream config;
  config << DefaultEnrichmentConfig()
         << "<initial_feed>" << initial_feed_kg << "</initial_feed>"
         << "<swu_capacity>" << swu_capacity << "</swu_capacity>";

  int simdur = 1;

  cyclus::MockSim sim(cyclus::AgentSpec
          (":cycamore:Enrichment"), config.str(), simdur);

  sim.AddRecipe("natu1", c_natu1());
  sim.AddRecipe("heu", c_heu());

  sim.AddSink("enr_u")
    .recipe("heu")
    .capacity(requested_product_kg)
    .Finalize();

  int id = sim.Run();

  std::vector<Cond> conds;
  conds.push_back(Cond("Commodity", "==", std::string("enr_u")));
  QueryResult qr = sim.db().Query("Transactions", &conds);
  ASSERT_EQ(1, qr.rows.size());
  Material::Ptr m = sim.GetMaterial(qr.GetVal<int>("ResourceId"));
  cyclus::toolkit::Assays assays(kNaturalFeedAssay, kHeuAssay, kTailsAssay);
  const double swu_per_kg = cyclus::toolkit::SwuRequired(1.0, assays);
  EXPECT_NEAR(swu_capacity / swu_per_kg, m->quantity(), cyclus::eps_rsrc());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, CheckCapConstraint) {
  // Tests that a request for more material than is available in
  // inventory is partially filled with only the inventory quantity.

  const double requested_product_kg = 10.0;
  const double initial_feed_kg = 243.0;  // Enough feed for about half the order.

  std::ostringstream config;
  config << DefaultEnrichmentConfig()
         << "<initial_feed>" << initial_feed_kg << "</initial_feed>";

  int simdur = 1;

  cyclus::MockSim sim(cyclus::AgentSpec
          (":cycamore:Enrichment"), config.str(), simdur);


  sim.AddRecipe("natu1", c_natu1());
  sim.AddRecipe("heu", c_heu());

  sim.AddSink("enr_u")
    .recipe("heu")
    .capacity(requested_product_kg)
    .Finalize();

  int id = sim.Run();

  std::vector<Cond> conds;
  conds.push_back(Cond("Commodity", "==", std::string("enr_u")));
  QueryResult qr = sim.db().Query("Transactions", &conds);
  ASSERT_EQ(1, qr.rows.size());
  Material::Ptr m = sim.GetMaterial(qr.GetVal<int>("ResourceId"));
  cyclus::toolkit::Assays assays(kNaturalFeedAssay, kHeuAssay, kTailsAssay);
  const double feed_kg_per_product_kg = cyclus::toolkit::FeedQty(1.0, assays);
  EXPECT_NEAR(initial_feed_kg / feed_kg_per_product_kg, m->quantity(),
              cyclus::eps_rsrc());
}

TEST_F(EnrichmentTest, CheckInitialInventory) {
  // Initial tails should be available at time zero at the configured mass assay.
  const double initial_tails_kg = 500.0;
  std::ostringstream config;
  config << DefaultEnrichmentConfig()
         << "<initial_tails>" << initial_tails_kg << "</initial_tails>";
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Enrichment"), config.str(), 1);
  sim.AddRecipe("natu1", c_natu1());
  sim.AddSink("tails").Finalize();
  int id = sim.Run();

  std::vector<Cond> conds = {Cond("Time", "==", 0),
                            Cond("AgentId", "==", id)};
  QueryResult supply = sim.db().Query("TimeSeriessupplytails", &conds);
  ASSERT_EQ(1, supply.rows.size());
  EXPECT_DOUBLE_EQ(initial_tails_kg, supply.GetVal<double>("Value"));

  conds = {Cond("SenderId", "==", id)};
  QueryResult trades = sim.db().Query("Transactions", &conds);
  ASSERT_EQ(1, trades.rows.size());
  EXPECT_EQ("tails", trades.GetVal<std::string>("Commodity"));
  EXPECT_EQ(0, trades.GetVal<int>("Time"));
  Material::Ptr delivered = sim.GetMaterial(trades.GetVal<int>("ResourceId"));
  EXPECT_DOUBLE_EQ(initial_tails_kg, delivered->quantity());
  EXPECT_DOUBLE_EQ(kTailsAssay, cyclus::toolkit::UraniumAssayMass(delivered));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, ZeroSWUCapacity) {
  // With feed and a valid product order in the same exchange, a zero SWU
  // budget should idle production while allowing existing tails to ship.
  const double initial_feed_kg = 100.0;
  const double initial_tails_kg = 1.0;
  const double requested_product_kg = 1.0;
  const double swu_capacity = 0.0;

  std::ostringstream config;
  config << DefaultEnrichmentConfig()
         << "<initial_feed>" << initial_feed_kg << "</initial_feed>"
         << "<initial_tails>" << initial_tails_kg << "</initial_tails>"
         << "<swu_capacity>" << swu_capacity << "</swu_capacity>";
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Enrichment"), config.str(), 1);
  sim.AddRecipe("natu1", c_natu1());
  sim.AddRecipe("leu", c_leu());
  sim.AddSink("enr_u")
      .recipe("leu")
      .capacity(requested_product_kg)
      .Finalize();
  sim.AddSink("tails").Finalize();
  int id = sim.Run();

  std::vector<Cond> conds = {Cond("SenderId", "==", id)};
  QueryResult trades = sim.db().Query("Transactions", &conds);
  ASSERT_EQ(1, trades.rows.size());
  EXPECT_EQ("tails", trades.GetVal<std::string>("Commodity"));
  Material::Ptr delivered = sim.GetMaterial(trades.GetVal<int>("ResourceId"));
  EXPECT_DOUBLE_EQ(initial_tails_kg, delivered->quantity());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, RequestEnrich) {
  // A request at the maximum assay can trade, while a richer one cannot.

  const double requested_leu_kg = 1.0;
  std::ostringstream config;
  config << DefaultEnrichmentConfig()
         << "<max_enrich>" << kLeuAssay << "</max_enrich>";

  int simdur = 2;
  cyclus::MockSim sim(cyclus::AgentSpec
          (":cycamore:Enrichment"), config.str(), simdur);
  sim.AddRecipe("natu1", c_natu1());
  sim.AddRecipe("leu", c_leu());
  sim.AddRecipe("heu", c_heu());

  sim.AddSource("natu")
    .recipe("natu1")
    .Finalize();
  sim.AddSink("enr_u")
    .recipe("leu")
    .capacity(requested_leu_kg)
    .Finalize();
  sim.AddSink("enr_u")
    .recipe("heu")
    .Finalize();

  int id = sim.Run();

  std::vector<Cond> conds;
  conds.push_back(Cond("Commodity", "==", std::string("enr_u")));
  QueryResult qr = sim.db().Query("Transactions", &conds);
  Material::Ptr m = sim.GetMaterial(qr.GetVal<int>("ResourceId"));

  // Should be only one transaction out of the EF,
  // and it should be 1kg of LEU
  EXPECT_EQ(1.0, qr.rows.size());
  const double quantity_tolerance_kg = 0.01;
  EXPECT_NEAR(requested_leu_kg, m->quantity(), quantity_tolerance_kg) <<
    "Not providing the requested quantity" ;

  CompMap got = m->comp()->mass();
  CompMap want = c_leu()->mass();
  cyclus::compmath::Normalize(&got);
  cyclus::compmath::Normalize(&want);

  CompMap::iterator it;
  for (it = want.begin(); it != want.end(); ++it) {
    EXPECT_DOUBLE_EQ(it->second, got[it->first]) <<
      "nuclide qty off: " << pyne::nucname::name(it->first);
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, TradeTails) {
  // this tests whether tails are being traded.

  std::string config = DefaultEnrichmentConfig();

  // time 1-source to EF, 2-Enrich, add to tails, 3-tails avail. for trade
  int simdur = 3;
  cyclus::MockSim sim(cyclus::AgentSpec
          (":cycamore:Enrichment"), config, simdur);
  sim.AddRecipe("natu1", c_natu1());
  sim.AddRecipe("leu", c_leu());

  sim.AddSource("natu")
    .recipe("natu1")
    .Finalize();
  sim.AddSink("enr_u")
    .recipe("leu")
    .Finalize();
   sim.AddSink("tails")
    .Finalize();

  int id = sim.Run();

  std::vector<Cond> conds;
  conds.push_back(Cond("Commodity", "==", std::string("tails")));
  QueryResult qr = sim.db().Query("Transactions", &conds);

  // Should be exactly one tails transaction
  EXPECT_EQ(1, qr.rows.size());

}
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, TailsQty) {
  // this tests whether tails are being traded at correct quantity when
  // requested amount is larger than qty in a single tails-buffer element

  const double product_kg_per_sink = 0.5;
  const int tails_trade_time = 2;  // Feed arrives at 0 and product ships at 1.
  std::string config = DefaultEnrichmentConfig();

  int simdur = tails_trade_time + 1;
  cyclus::MockSim sim(cyclus::AgentSpec
          (":cycamore:Enrichment"), config, simdur);
  sim.AddRecipe("natu1", c_natu1());
  sim.AddRecipe("leu", c_leu());

  sim.AddSource("natu")
    .recipe("natu1")
    .Finalize();
  sim.AddSink("enr_u")
    .recipe("leu")
    .capacity(product_kg_per_sink)
    .Finalize();
  sim.AddSink("enr_u")
    .recipe("leu")
    .capacity(product_kg_per_sink)
    .Finalize();
  sim.AddSink("tails")
    .Finalize();

  int id = sim.Run();

  std::vector<Cond> conds;
  conds.push_back(Cond("Commodity", "==", std::string("tails")));
  QueryResult qr = sim.db().Query("Transactions", &conds);
  // Each product delivery generated one lot of tails. Both lots are sold
  // in the same exchange, and each delivery must match its own lot.
  ASSERT_EQ(2, qr.rows.size());
  cyclus::toolkit::Assays assays(kNaturalFeedAssay, kLeuAssay, kTailsAssay);
  const double expected_lot_mass =
      cyclus::toolkit::TailsQty(product_kg_per_sink, assays);
  for (std::size_t i = 0; i < qr.rows.size(); ++i) {
    EXPECT_EQ(tails_trade_time, qr.GetVal<int>("Time", i));
    Material::Ptr m = sim.GetMaterial(qr.GetVal<int>("ResourceId", i));
    EXPECT_NEAR(expected_lot_mass, m->quantity(), cyclus::eps_rsrc());
    EXPECT_NEAR(kTailsAssay, cyclus::toolkit::UraniumAssayMass(m), cyclus::eps());
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, BidPrefs) {
  // This tests that natu sources are preference-ordered by
  // U235 content

  const double feed_capacity_kg = 1.0;
  std::ostringstream config;
  config << DefaultEnrichmentConfig()
         << "<max_feed_inventory>" << feed_capacity_kg
         << "</max_feed_inventory>";

  int simdur = 1;
  cyclus::MockSim sim(cyclus::AgentSpec
          (":cycamore:Enrichment"), config.str(), simdur);
  sim.AddRecipe("natu1", c_natu1());
  sim.AddRecipe("natu2", c_natu2());

  sim.AddSource("natu")
    .recipe("natu1")
    .capacity(feed_capacity_kg)
    .Finalize();

  sim.AddSource("natu")
    .recipe("natu2")
    .capacity(feed_capacity_kg)
    .Finalize();

  int id = sim.Run();

  std::vector<Cond> conds;
  conds.push_back(Cond("Commodity", "==", std::string("natu")));
  QueryResult qr = sim.db().Query("Transactions", &conds);

  // should trade only with #2 since it has higher U235
  EXPECT_EQ(1, qr.rows.size());

  Material::Ptr m = sim.GetMaterial(qr.GetVal<int>("ResourceId"));
  CompMap got = m->comp()->mass();
  CompMap want = c_natu2()->mass();
  cyclus::compmath::Normalize(&got);
  cyclus::compmath::Normalize(&want);

  CompMap::iterator it;
  for (it = want.begin(); it != want.end(); ++it) {
    EXPECT_DOUBLE_EQ(it->second, got[it->first]) <<
      "nuclide qty off: " << pyne::nucname::name(it->first);
  }

}
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, NoBidPrefs) {
  // This tests that preference-ordering for sources
  // turns off correctly if flag is used

  const double feed_kg_per_source = 1.0;
  const double max_feed_inventory = 2 * feed_kg_per_source;
  const double unit_cost_mod = 0.25;
  std::ostringstream config;
  config << DefaultEnrichmentConfig()
         << "<max_feed_inventory>" << max_feed_inventory
         << "</max_feed_inventory>"
         << "<order_prefs>0</order_prefs>"
         << "<unit_cost_mod>" << unit_cost_mod << "</unit_cost_mod>";

  int simdur = 1;
  cyclus::MockSim sim(cyclus::AgentSpec
          (":cycamore:Enrichment"), config.str(), simdur);
  sim.AddRecipe("natu1", c_natu1());
  sim.AddRecipe("natu2", c_natu2());

  sim.AddSource("natu")
    .recipe("natu1")
    .capacity(feed_kg_per_source)
    .Finalize();

  sim.AddSource("natu")
    .recipe("natu2")
    .capacity(feed_kg_per_source)
    .Finalize();

  int id = sim.Run();

  std::vector<Cond> conds;
  conds.push_back(Cond("Commodity", "==", std::string("natu")));
  QueryResult qr = sim.db().Query("Transactions", &conds);

  // Both sources fit even with ranking enabled, so check the arc costs.
  ASSERT_EQ(2, qr.rows.size());
  for (std::size_t i = 0; i < qr.rows.size(); ++i) {
    EXPECT_DOUBLE_EQ(unit_cost_mod, qr.GetVal<double>("UnitCostMod", i));
    EXPECT_DOUBLE_EQ(qr.GetVal<double>("UnitCost", i) + unit_cost_mod,
                     qr.GetVal<double>("ArcCost", i));
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, ZeroU235) {
  // Test that offers of natu with no u235 content are rejected

  const double max_feed_inventory = 1.0;
  const double eligible_feed_kg = 0.5;
  std::ostringstream config;
  config << DefaultEnrichmentConfig()
         << "<max_feed_inventory>" << max_feed_inventory
         << "</max_feed_inventory>";

  int simdur = 1;
  cyclus::MockSim sim(cyclus::AgentSpec
          (":cycamore:Enrichment"), config.str(), simdur);
  sim.AddRecipe("no_u235", c_nou235());
  sim.AddRecipe("natu1", c_natu1());

  sim.AddSource("natu")
    .recipe("no_u235")
    .capacity(max_feed_inventory)
    .Finalize();
  // The eligible supplier leaves room for the rejected offer to trade.
  sim.AddSource("natu").recipe("natu1").capacity(eligible_feed_kg).Finalize();

  int id = sim.Run();

  std::vector<Cond> conds;
  conds.push_back(Cond("Commodity", "==", std::string("natu")));
  conds.push_back(Cond("ReceiverId", "==", id));
  QueryResult trades = sim.db().Query("Transactions", &conds);
  ASSERT_EQ(1, trades.rows.size());
  Material::Ptr delivered = sim.GetMaterial(trades.GetVal<int>("ResourceId"));
  EXPECT_DOUBLE_EQ(eligible_feed_kg, delivered->quantity());
  EXPECT_DOUBLE_EQ(kNaturalFeedAssay, cyclus::toolkit::UraniumAssayMass(delivered));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EnrichmentTest::SetUp() {
  cyclus::Env::SetNucDataPath();
  cyclus::Context* ctx = tc_.get();
  src_facility = new Enrichment(ctx);
  trader = tc_.trader();
  InitParameters();
  SetUpSource();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EnrichmentTest::TearDown() {
  delete src_facility;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EnrichmentTest::InitParameters() {
  cyclus::Context* ctx = tc_.get();

  feed_commod = "incommod";
  product_commod = "outcommod";
  tails_commod = "tailscommod";

  feed_recipe = "recipe";
  feed_assay = 0.0072;

  CompMap v;
  v[kU235] = feed_assay;
  v[kU238] = 1 - feed_assay;
  recipe = cyclus::Composition::CreateFromMass(v);
  ctx->AddRecipe(feed_recipe, recipe);

  tails_assay = 0.002;
  swu_capacity = 100;
  max_enrich = 1.0;
  inv_size = 5;

  reserves = 105.5;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EnrichmentTest::SetUpSource() {
  src_facility->feed_recipe = feed_recipe;
  src_facility->feed_commod = feed_commod;
  src_facility->product_commod = product_commod;
  src_facility->tails_commod = tails_commod;
  src_facility->tails_assay = tails_assay;
  src_facility->max_enrich = max_enrich;
  src_facility->SetMaxInventorySize(inv_size);
  src_facility->SwuCapacity(swu_capacity);
  src_facility->initial_feed = reserves;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Material::Ptr EnrichmentTest::GetMat(double qty) {
  return Material::CreateUntracked(qty,
                                           tc_.get()->GetRecipe(feed_recipe));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EnrichmentTest::DoAddMat(Material::Ptr mat) {
  src_facility->AddMat_(mat);
}

void EnrichmentTest::AddTails(Material::Ptr mat) {
  src_facility->tails.Push(mat);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Material::Ptr EnrichmentTest::DoRequest() {
  return src_facility->Request_();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Material::Ptr
EnrichmentTest::DoOffer(Material::Ptr mat) {
  return src_facility->Offer_(mat);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Material::Ptr
EnrichmentTest::DoEnrich(Material::Ptr mat, double qty) {
  return src_facility->Enrich_(mat, qty);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, Request) {
  // Tests that quantity in material request is accurate
  double req = inv_size;
  double add = 0;
  Material::Ptr mat = DoRequest();
  EXPECT_DOUBLE_EQ(mat->quantity(), req);
  EXPECT_EQ(mat->comp(), tc_.get()->GetRecipe(feed_recipe));

  add = 2 * inv_size / 3;
  req -= add;
  DoAddMat(GetMat(add));
  mat = DoRequest();
  EXPECT_DOUBLE_EQ(mat->quantity(), req);
  EXPECT_EQ(mat->comp(), tc_.get()->GetRecipe(feed_recipe));

  add = inv_size / 3;
  req = 0;
  DoAddMat(GetMat(add));
  mat = DoRequest();
  EXPECT_DOUBLE_EQ(mat->quantity(), req);
  EXPECT_EQ(mat->comp(), tc_.get()->GetRecipe(feed_recipe));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, ValidReq) {
  // Product requests use the mass assay, just like the SWU calculation.
  using cyclus::Composition;

  const double request_kg = 1.0;  // Only the composition matters.

  CompMap v1;
  v1[kU235] = 1;
  Material::Ptr mat = Material::CreateUntracked
    (request_kg,Composition::CreateFromAtom(v1));
  EXPECT_FALSE(src_facility->ValidReq(mat));  // u238 = 0

  CompMap v2;
  v2[kU235] = tails_assay;
  v2[kU238] = 1 - tails_assay;
  mat = Material::CreateUntracked(request_kg, Composition::CreateFromMass(v2));
  EXPECT_FALSE(src_facility->ValidReq(mat));

  // This request would pass an atom-fraction comparison but is below the
  // mass-assay threshold.
  const double relative_assay_offset = 0.005;
  const double delta = tails_assay * relative_assay_offset;
  CompMap below;
  below[kU235] = tails_assay - delta;
  below[kU238] = 1.0 - below[kU235];
  mat = Material::CreateUntracked(request_kg, Composition::CreateFromMass(below));
  ASSERT_GT(cyclus::toolkit::MatQuery(mat).atom_frac(kU235), tails_assay);
  EXPECT_FALSE(src_facility->ValidReq(mat));

  CompMap above;
  above[kU235] = tails_assay + delta;
  above[kU238] = 1.0 - above[kU235];
  mat = Material::CreateUntracked(request_kg, Composition::CreateFromMass(above));
  EXPECT_TRUE(src_facility->ValidReq(mat));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, ConstraintConverters) {
    // Tests the SWU and NatU converters to make sure that amount of
    // feed and SWU required are correct to fulfill the enrichment request.
  using cyclus::Composition;

  cyclus::Env::SetNucDataPath();

  const double requested_product_kg = 5.0;
  const double product_assay = 0.05;
  const double pu_to_uranium_mass_ratio = 0.5;
  const double comparison_tolerance = 0.001;
  CompMap v;
  v[kU235] = product_assay;
  v[kU238] = 1.0 - product_assay;
  v[kPu239] = pu_to_uranium_mass_ratio;  // Excluded from the uranium assay.
  Material::Ptr target = Material::CreateUntracked(
      requested_product_kg, Composition::CreateFromMass(v));

  const double feed_uranium_fraction = 0.8;
  SWUConverter swuc(feed_assay, tails_assay);
  NatUConverter pure_feed(feed_assay, tails_assay, 1.0);
  NatUConverter diluted_feed(feed_assay, tails_assay, feed_uranium_fraction);

  Material::Ptr offer = DoOffer(target);

  EXPECT_NEAR(swuc.convert(target), swuc.convert(offer), comparison_tolerance);
  EXPECT_NEAR(pure_feed.convert(offer) / feed_uranium_fraction,
              diluted_feed.convert(offer), comparison_tolerance);
  EXPECT_NEAR(diluted_feed.convert(target), diluted_feed.convert(offer),
              comparison_tolerance);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, Enrich) {
  // this test asks the facility to enrich a material that results in an amount
  // of natural uranium required that is exactly its inventory level. that
  // inventory will be comprised of two materials to test the manifest/absorb
  // strategy employed in Enrich_.
  using cyclus::toolkit::MatQuery;
  using cyclus::Composition;
  using cyclus::toolkit::Assays;
  using cyclus::toolkit::UraniumAssayMass;
  using cyclus::toolkit::SwuRequired;
  using cyclus::toolkit::FeedQty;

  const double delivered_product_kg = 5.0;
  const double requested_product_kg = 15.0;
  const double product_assay = 0.05;
  const double feed_shortfall_kg = 1.0;
  CompMap v;
  v[kU235] = product_assay;
  v[kU238] = 1 - product_assay;
  // The target describes the order, while the trade determines the fill.
  Material::Ptr target = Material::CreateUntracked(
      requested_product_kg, Composition::CreateFromMass(v));

  Assays assays(feed_assay, UraniumAssayMass(target), tails_assay);
  double swu_req = SwuRequired(delivered_product_kg, assays);
  double natu_req = FeedQty(delivered_product_kg, assays);
  double tails_qty = TailsQty(delivered_product_kg, assays);

  double swu_cap = swu_req * 5;  // Keep SWU from limiting this test.
  src_facility->SwuCapacity(swu_cap);
  src_facility->SetMaxInventorySize(natu_req);
  DoAddMat(GetMat(natu_req / 2));
  DoAddMat(GetMat(natu_req / 2));

  Material::Ptr response;
  ASSERT_NO_THROW(response = DoEnrich(target, delivered_product_kg));
  EXPECT_DOUBLE_EQ(src_facility->Tails().quantity(), tails_qty);

  MatQuery q(response);
  EXPECT_EQ(response->quantity(), delivered_product_kg);
  EXPECT_EQ(q.mass_frac(kU235), product_assay);
  EXPECT_EQ(q.mass_frac(kU238), 1 - product_assay);

  // test too much natu request
  DoAddMat(GetMat(natu_req - feed_shortfall_kg));
  EXPECT_THROW(response = DoEnrich(target, delivered_product_kg), cyclus::Error);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, Response) {
  // Use a real product bid for two awards. An oversized batch must fail
  // before consuming feed, and an exact-budget retry must succeed.
  using cyclus::Trade;
  using cyclus::toolkit::Assays;
  using cyclus::toolkit::FeedQty;
  using cyclus::toolkit::SwuRequired;

  const double product_kg_at_capacity = 5.0;
  const double product_assay = 0.05;
  const double award_kg = product_kg_at_capacity / 2.0;
  const double excess_award_kg = 1.0;
  CompMap recipe;
  recipe[kU235] = product_assay;
  recipe[kU238] = 1.0 - product_assay;
  const double requested_product_kg = product_kg_at_capacity * 2.0;
  Material::Ptr target = Material::CreateUntracked(
      requested_product_kg, cyclus::Composition::CreateFromMass(recipe));
  Assays assays(feed_assay, product_assay, tails_assay);
  double feed_req = FeedQty(product_kg_at_capacity, assays);
  src_facility->SetMaxInventorySize(feed_req * 4);
  src_facility->SwuCapacity(SwuRequired(product_kg_at_capacity, assays));
  DoAddMat(GetMat(feed_req * 2));

  auto request_port = boost::make_shared<cyclus::RequestPortfolio<Material>>();
  auto* req = request_port->AddRequest(target, trader, product_commod);
  cyclus::CommodMap<Material>::type requests;
  requests[product_commod].push_back(req);
  auto ports = src_facility->GetMatlBids(requests);
  ASSERT_EQ(1, ports.size());
  ASSERT_EQ(1, (*ports.begin())->bids().size());
  auto* bid = *(*ports.begin())->bids().begin();

  double inventory_space = DoRequest()->quantity();
  std::vector<Trade<Material>> trades = {
      Trade<Material>(req, bid, award_kg),
      Trade<Material>(req, bid, award_kg + excess_award_kg)};
  std::vector<std::pair<Trade<Material>, Material::Ptr>> responses;
  EXPECT_THROW(src_facility->GetMatlTrades(trades, responses), cyclus::ValueError);
  ASSERT_TRUE(responses.empty());
  EXPECT_DOUBLE_EQ(inventory_space, DoRequest()->quantity());
  EXPECT_DOUBLE_EQ(0.0, src_facility->Tails().quantity());

  trades.back().amt = award_kg;
  ASSERT_NO_THROW(src_facility->GetMatlTrades(trades, responses));
  ASSERT_EQ(2, responses.size());
  for (const auto& response : responses) {
    EXPECT_DOUBLE_EQ(award_kg, response.second->quantity());
  }
  EXPECT_NEAR(inventory_space + feed_req, DoRequest()->quantity(),
              cyclus::eps_rsrc());
  const double expected_tails_kg = feed_req - product_kg_at_capacity;
  EXPECT_NEAR(expected_tails_kg, src_facility->Tails().quantity(),
              cyclus::eps_rsrc());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, TailsRespectMatchedLot) {
  // Award two partial trades against the later lot and one against the front
  // lot. FIFO fulfillment would deliver the wrong composition in this order.
  const double first_lot_kg = 2.0;
  const double second_lot_kg = 3.0;
  const double award_kg = 1.0;
  Material::Ptr first = Material::CreateUntracked(first_lot_kg, c_nou235());
  Material::Ptr second = Material::CreateUntracked(second_lot_kg, c_natu1());
  AddTails(first);
  AddTails(second);

  auto request_port = boost::make_shared<cyclus::RequestPortfolio<Material>>();
  auto* req = request_port->AddRequest(
      GetMat(first_lot_kg + second_lot_kg), trader, tails_commod);
  cyclus::CommodMap<Material>::type requests;
  requests[tails_commod].push_back(req);
  auto ports = src_facility->GetMatlBids(requests);
  ASSERT_EQ(2, ports.size());

  std::map<Material::Ptr, cyclus::Bid<Material>*> bids;
  for (const auto& port : ports) {
    ASSERT_EQ(1, port->bids().size());
    ASSERT_EQ(1, port->constraints().size());
    auto* bid = *port->bids().begin();
    EXPECT_DOUBLE_EQ(bid->offer()->quantity(),
                     port->constraints().begin()->capacity());
    bids.emplace(bid->offer(), bid);
  }
  ASSERT_EQ(1, bids.count(first));
  ASSERT_EQ(1, bids.count(second));
  using cyclus::Trade;
  std::vector<Trade<Material>> trades = {
      Trade<Material>(req, bids.at(second), award_kg),
      Trade<Material>(req, bids.at(first), award_kg),
      Trade<Material>(req, bids.at(second), award_kg)};
  std::vector<std::pair<Trade<Material>, Material::Ptr>> responses;
  ASSERT_NO_THROW(src_facility->GetMatlTrades(trades, responses));
  ASSERT_EQ(trades.size(), responses.size());
  for (std::size_t i = 0; i < trades.size(); ++i) {
    EXPECT_EQ(trades[i].bid->offer()->comp(), responses[i].second->comp());
    EXPECT_DOUBLE_EQ(trades[i].amt, responses[i].second->quantity());
  }
  const double first_remaining_kg = first_lot_kg - award_kg;
  const double second_remaining_kg = second_lot_kg - 2 * award_kg;
  EXPECT_DOUBLE_EQ(first_remaining_kg, first->quantity());
  EXPECT_DOUBLE_EQ(second_remaining_kg, second->quantity());
  EXPECT_DOUBLE_EQ(first_remaining_kg + second_remaining_kg,
                   src_facility->Tails().quantity());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, CostFlow) {
  const double feed_uranium_fraction = 0.5;
  const double feed_quantity = 20.0;
  const double initial_feed_quantity = 8.0;
  const double unit_cost = 3.0;
  const double unit_cost_mod = 0.25;
  const double requested_product_quantity = 5.0;

  std::stringstream config;
  config << "<feed_commod>feed</feed_commod>"
         << "<feed_recipe>diluted_feed</feed_recipe>"
         << "<product_commod>product</product_commod>"
         << "<tails_commod>tails</tails_commod>"
         << "<tails_assay>" << kTailsAssay << "</tails_assay>"
         << "<initial_feed>" << initial_feed_quantity << "</initial_feed>"
         << "<max_feed_inventory>" << feed_quantity << "</max_feed_inventory>"
         << "<unit_cost>" << unit_cost << "</unit_cost>"
         << "<unit_cost_mod>" << unit_cost_mod << "</unit_cost_mod>";
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Enrichment"), config.str(), 3);
  CompMap feed;
  feed[kU235] = kNaturalFeedAssay * feed_uranium_fraction;
  feed[kU238] = (1.0 - kNaturalFeedAssay) * feed_uranium_fraction;
  feed[kO16] = 1.0 - feed_uranium_fraction;
  sim.AddRecipe("diluted_feed", cyclus::Composition::CreateFromMass(feed));
  sim.AddRecipe("leu", c_leu());
  sim.AddSource("feed")
      .recipe("diluted_feed")
      .capacity(feed_quantity)
      .lifetime(1)
      .Finalize();
  sim.AddSink("product")
      .recipe("leu")
      .capacity(requested_product_quantity)
      .start(1)
      .lifetime(1)
      .Finalize();
  sim.AddSink("tails").start(2).Finalize();

  sim.Run();

  std::vector<Cond> conds(1, Cond("Commodity", "==", std::string("feed")));
  QueryResult incoming = sim.db().Query("Transactions", &conds);
  ASSERT_EQ(1, incoming.rows.size());
  double feed_unit_value = incoming.GetVal<double>("UnitCost");
  EXPECT_DOUBLE_EQ(cyclus::kDefaultUnitCost, feed_unit_value);
  Material::Ptr purchased = sim.GetMaterial(incoming.GetVal<int>("ResourceId"));
  EXPECT_DOUBLE_EQ(feed_quantity - initial_feed_quantity, purchased->quantity());
  EXPECT_DOUBLE_EQ(unit_cost_mod, incoming.GetVal<double>("UnitCostMod"));
  EXPECT_NEAR(feed_unit_value + unit_cost_mod -
                  kNaturalFeedAssay * feed_uranium_fraction,
              incoming.GetVal<double>("ArcCost"), cyclus::eps());

  cyclus::toolkit::Assays assays(kNaturalFeedAssay, kLeuAssay, kTailsAssay);
  double feed_per_kg =
      cyclus::toolkit::FeedQty(1.0, assays) / feed_uranium_fraction;
  double swu_per_kg = cyclus::toolkit::SwuRequired(1.0, assays);
  // Initial inventory was created without a purchase cost.
  double blended_feed_value =
      purchased->quantity() * feed_unit_value / feed_quantity;
  double expected_unit_cost =
      feed_per_kg * blended_feed_value + swu_per_kg * unit_cost;

  conds[0] = Cond("Commodity", "==", std::string("product"));
  QueryResult product = sim.db().Query("Transactions", &conds);
  ASSERT_EQ(1, product.rows.size());
  Material::Ptr delivered = sim.GetMaterial(product.GetVal<int>("ResourceId"));
  EXPECT_NEAR(feed_quantity / feed_per_kg, delivered->quantity(), cyclus::eps());
  EXPECT_NEAR(expected_unit_cost, product.GetVal<double>("UnitCost"),
              cyclus::eps());
  EXPECT_NEAR(expected_unit_cost, product.GetVal<double>("ArcCost"),
              cyclus::eps());

  QueryResult work = sim.db().Query("Enrichments", NULL);
  ASSERT_EQ(1, work.rows.size());
  EXPECT_NEAR(feed_quantity, work.GetVal<double>("Natural_Uranium"),
              cyclus::eps());
  EXPECT_NEAR(delivered->quantity() * swu_per_kg, work.GetVal<double>("SWU"),
              cyclus::eps());

  conds[0] = Cond("Commodity", "==", std::string("tails"));
  QueryResult tails = sim.db().Query("Transactions", &conds);
  ASSERT_EQ(1, tails.rows.size());
  EXPECT_DOUBLE_EQ(0.0, tails.GetVal<double>("UnitCost"));
  EXPECT_DOUBLE_EQ(0.0, tails.GetVal<double>("ArcCost"));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(EnrichmentTest, PositionInitialize) {
  // this tests verifies the initialization of the latitude variable

  std::string config = DefaultEnrichmentConfig() +
      "<max_feed_inventory>1.0</max_feed_inventory>";

  int simdur = 1;
  cyclus::MockSim sim(cyclus::AgentSpec
          (":cycamore:Enrichment"), config, simdur);
  sim.AddRecipe("natu1", c_natu1());

  sim.AddSource("natu")
    .recipe("natu1")
    .Finalize();

  int id = sim.Run();

  QueryResult qr = sim.db().Query("AgentPosition", NULL);
  EXPECT_EQ(qr.GetVal<double>("Latitude"), 0.0);
  EXPECT_EQ(qr.GetVal<double>("Longitude"), 0.0);
}

TEST_F(EnrichmentTest, PositionInitialize2) {
  // this tests verifies the initialization of the longitude
  // variable

  const double latitude = 50.0;
  const double longitude = 35.0;
  std::ostringstream config;
  config << DefaultEnrichmentConfig()
         << "<max_feed_inventory>1.0</max_feed_inventory>"
         << "<latitude>" << latitude << "</latitude>"
         << "<longitude>" << longitude << "</longitude>";

  int simdur = 1;
  cyclus::MockSim sim(cyclus::AgentSpec
          (":cycamore:Enrichment"), config.str(), simdur);
  sim.AddRecipe("natu1", c_natu1());

  sim.AddSource("natu")
    .recipe("natu1")
    .Finalize();

  int id = sim.Run();

  QueryResult qr = sim.db().Query("AgentPosition", NULL);
  EXPECT_EQ(qr.GetVal<double>("Latitude"), latitude);
  EXPECT_EQ(qr.GetVal<double>("Longitude"), longitude);
}


}  // namespace cycamore

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
cyclus::Agent* EnrichmentConstructor(cyclus::Context* ctx) {
  return new cycamore::Enrichment(ctx);
}

// required to get functionality in cyclus agent unit tests library
#ifndef CYCLUS_AGENT_TESTS_CONNECTED
int ConnectAgentTests();
static int cyclus_agent_tests_connected = ConnectAgentTests();
#define CYCLUS_AGENT_TESTS_CONNECTED cyclus_agent_tests_connected
#endif  // CYCLUS_AGENT_TESTS_CONNECTED

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
INSTANTIATE_TEST_SUITE_P(EnrichmentFac, FacilityTests,
                        Values(&EnrichmentConstructor));
INSTANTIATE_TEST_SUITE_P(EnrichmentFac, AgentTests,
                        Values(&EnrichmentConstructor));
