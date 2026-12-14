#include "mixer.h"

#include <limits>
#include <sstream>

#include "agent_tests.h"
#include "context.h"
#include "cyclus.h"
#include "equality_helpers.h"
#include "facility_tests.h"

#include <gtest/gtest.h>

using cyclus::QueryResult;

namespace cycamore {

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

typedef std::vector<
    std::pair<std::pair<double, double>, std::map<std::string, double> > >
    t_instream;

cyclus::Composition::Ptr c_pustream() {
  using pyne::nucname::id;

  cyclus::CompMap m;
  m[id("pu239")] = 100;
  m[id("pu240")] = 10;
  m[id("pu241")] = 1;
  m[id("pu242")] = 1;
  return cyclus::Composition::CreateFromMass(m);
};

cyclus::Composition::Ptr c_natu() {
  using pyne::nucname::id;

  cyclus::CompMap m;
  m[id("u235")] = 0.007;
  m[id("u238")] = 0.993;
  return cyclus::Composition::CreateFromMass(m);
};

cyclus::Composition::Ptr c_uox() {
  using pyne::nucname::id;

  cyclus::CompMap m;
  m[id("u235")] = 0.04;
  m[id("u238")] = 0.96;
  return cyclus::Composition::CreateFromMass(m);
};

class MixerTest : public ::testing::Test {
 public:
  typedef cyclus::toolkit::ResBuf<cyclus::Material> InvBuffer;

  cyclus::TestContext tc_;
  Mixer* mf_facility_;

  virtual void SetUp() {
    // Direct Mixer calls record time series through the Python hooks.
    cyclus::PyStart();
    mf_facility_ = new Mixer(tc_.get());

    std::vector<std::map<std::string, double> > in_commods;
    {
      std::map<std::string, double> in_com;
      in_com.insert({"in_c1", cyclus::kDefaultUnitCostMod});
      in_commods.push_back(in_com);
    }
    {
      std::map<std::string, double> in_com;
      in_com.insert({"in_c2", cyclus::kDefaultUnitCostMod});
      in_commods.push_back(in_com);
    }
    {
      std::map<std::string, double> in_com;
      in_com.insert({"in_c3", cyclus::kDefaultUnitCostMod});
      in_commods.push_back(in_com);
    }

    std::vector<double> in_ratios = {1, 1, 1};
    std::vector<double> in_caps = {30, 20, 10};
    SetIn_stream(in_commods, in_ratios,  in_caps);

    SetOutStream_comds("out_com");
  }
  virtual void TearDown() {
    delete mf_facility_;
    cyclus::PyStop();
  }

  std::vector<std::map<std::string, double> > in_coms;
  std::vector<double> in_frac;
  std::vector<double> in_cap;

  std::string out_com;
  double out_cap;

  double throughput;

  void SetThroughput(double thpt) {
    throughput = thpt;
    mf_facility_->throughput = thpt;
  }

  void SetInputRecipes(const std::vector<std::string>& recipes) {
    mf_facility_->in_recipes = recipes;
  }

  void SetIn_stream(t_instream streams) {
    mf_facility_->streams_ = streams;

    in_frac.clear();
    in_cap.clear();
    for (int i = 0; i < streams.size(); i++) {
      in_frac.push_back(streams[i].first.first);
      in_cap.push_back(streams[i].first.second);
    }
  }

  void SetIn_stream(std::vector<std::map<std::string, double> > in_stream,
                    std::vector<double> ratios, std::vector<double> caps) {
    t_instream instream_tmp;
    for (int i = 0; i < in_stream.size(); i++) {
      std::pair<double, double> info_mtp =
          std::pair<double, double>(ratios[i], caps[i]);
      instream_tmp.push_back(
          std::pair<std::pair<double, double>, std::map<std::string, double> >(
              info_mtp, in_stream[i]));
    }
    SetIn_stream(instream_tmp);
  }

  void SetStream_ratio(std::vector<double> new_ratios) {
    for (int i = 0; i < new_ratios.size(); i++) {
      mf_facility_->streams_[i].first.first = new_ratios[i];
    }

    mf_facility_->mixing_ratios = new_ratios;
  }

  void SetStream_capacity(std::vector<double> new_caps) {
    for (int i = 0; i < new_caps.size(); i++) {
      mf_facility_->streams_[i].first.second = new_caps[i];
    }

    mf_facility_->in_buf_sizes = new_caps;
  }

  void SetOutStream_comds(std::string com) {
    out_com = com;
    mf_facility_->out_commod = com;
  }

  void SetOutStream_capacity(double cap) {
    out_cap = cap;
    mf_facility_->out_buf_size = cap;
  }

  void SetInputInv(std::vector<cyclus::Material::Ptr> mat) {
    for (int i = 0; i < mat.size(); i++) {
      std::string name = "in_stream_" + std::to_string(i);
      mf_facility_->streambufs[name].Push(mat[i]);
    }
  }

  std::vector<double> GetStream_ratio() { return mf_facility_->mixing_ratios; }

  std::vector<double> GetStream_capacity() {
    return mf_facility_->in_buf_sizes;
  }

  std::string GetOutStream_comds() { return mf_facility_->out_commod; }

  double GetOutStream_capacity() { return mf_facility_->out_buf_size; }

  double GetThroughput() { return mf_facility_->throughput; }

  InvBuffer* GetOutPutBuffer() { return &mf_facility_->output; }

  std::map<std::string, InvBuffer> GetStreamBuffer() {
    return mf_facility_->streambufs;
  }
};

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(MixerTest, EqualStreamRatios) {
  const std::vector<double> equal_weights = {1.0, 1.0, 1.0};
  SetStream_ratio(equal_weights);
  mf_facility_->EnterNotify();

  const auto fractions = GetStream_ratio();
  ASSERT_EQ(equal_weights.size(), fractions.size());
  const double equal_share = 1.0 / equal_weights.size();
  for (double fraction : fractions) {
    EXPECT_DOUBLE_EQ(equal_share, fraction);
  }
}

// Test things about the mixing ratio normalisation.
TEST_F(MixerTest, StreamRatio) {
  // Checking renormalisation when sum of ratio is grester tham 1.
  std::vector<double> in_cap_ = {30, 20, 10};
  std::vector<double> in_frac_ = {2, 1, 5};
  in_cap_ = {30, 20, 10};

  SetStream_ratio(in_frac_);
  SetStream_capacity(in_cap_);
  SetOutStream_capacity(50);
  SetThroughput(cyclus::CY_LARGE_DOUBLE);
  mf_facility_->EnterNotify();

  std::vector<double> strm_ratio_ = GetStream_ratio();
  double sum = 0.0;
  for (int i = 0; i < strm_ratio_.size(); i++) {
    sum += strm_ratio_[i];
  }

  EXPECT_DOUBLE_EQ(sum, 1) << "Ratios normalized incorrectly: want 1, got "
                           << sum;

  // Checking renormalisation when sum of ratio is smaller tham 1.
  in_frac_ = {0.1, 0.2, 0.5};
  SetOutStream_capacity(50);
  SetThroughput(cyclus::CY_LARGE_DOUBLE);

  SetStream_ratio(in_frac_);
  mf_facility_->EnterNotify();
  strm_ratio_ = GetStream_ratio();

  sum = 0;
  for (int i = 0; i < strm_ratio_.size(); i++) {
    sum += strm_ratio_[i];
  }

  EXPECT_DOUBLE_EQ(sum, 1) << "Ratios normalized incorrectly: want 1, got "
                           << sum;
}

TEST_F(MixerTest, RejectsZeroStreamRatios) {
  SetStream_ratio({1.0, 0.0, 1.0});
  EXPECT_THROW(mf_facility_->EnterNotify(), cyclus::ValidationError);

  SetStream_ratio({0.0, 0.0, 0.0});
  EXPECT_THROW(mf_facility_->EnterNotify(), cyclus::ValidationError);
}

TEST_F(MixerTest, RejectsNegativeAndNonfiniteStreamRatios) {
  const double invalid_ratios[] = {
      -1.0, std::numeric_limits<double>::infinity(),
      std::numeric_limits<double>::quiet_NaN()};
  for (double ratio : invalid_ratios) {
    SetStream_ratio({1.0, ratio, 1.0});
    EXPECT_THROW(mf_facility_->EnterNotify(), cyclus::ValidationError);
  }
}

// Check the correct mixing cyclus::Composition
TEST_F(MixerTest, MixingComposition) {
  using cyclus::Material;

  std::vector<double> in_frac_ = {0.80, 0.15, 0.05};
  SetStream_ratio(in_frac_);

  SetOutStream_capacity(50);

  SetThroughput(cyclus::CY_LARGE_DOUBLE);

  std::vector<Material::Ptr> mat;
  mat.push_back(Material::CreateUntracked(in_cap[0], c_natu()));
  mat.push_back(Material::CreateUntracked(in_cap[1], c_pustream()));
  mat.push_back(Material::CreateUntracked(in_cap[2], c_uox()));

  SetInputInv(mat);
  mf_facility_->Tick();

  cyclus::CompMap v_0 = c_natu()->mass();
  cyclus::compmath::Normalize(&v_0, in_frac_[0]);
  cyclus::CompMap v_1 = c_pustream()->mass();
  cyclus::compmath::Normalize(&v_1, in_frac_[1]);
  cyclus::CompMap v_2 = c_uox()->mass();
  cyclus::compmath::Normalize(&v_2, in_frac_[2]);
  cyclus::CompMap v = v_0;
  v = cyclus::compmath::Add(v, v_1);
  v = cyclus::compmath::Add(v, v_2);

  InvBuffer* buffer = GetOutPutBuffer();
  Material::Ptr final_mat = cyclus::ResCast<Material>(buffer->PopBack());
  cyclus::CompMap final_comp = final_mat->comp()->mass();


  cyclus::compmath::Normalize(&v, 1);
  cyclus::compmath::Normalize(&final_comp, 1);

  cyclus::CompMap sum_v = cyclus::compmath::Add(v, final_comp);

  cyclus::CompMap::iterator it;
  for (it = sum_v.begin(); it != sum_v.end(); it++) {
    EXPECT_DOUBLE_EQ(final_comp[it->first], v[it->first])
        << "Unexpected difference on nuclide " << it->first << ".";
  }
}

// Check the throughput constrain
TEST_F(MixerTest, Throughput) {
  using cyclus::Material;

  std::vector<double> in_frac_ = {0.80, 0.15, 0.05};

  SetStream_ratio(in_frac_);

  SetOutStream_capacity(50);

  SetThroughput(0.5);

  std::vector<Material::Ptr> mat;
  mat.push_back(Material::CreateUntracked(in_cap[0], c_natu()));
  mat.push_back(Material::CreateUntracked(in_cap[1], c_pustream()));
  mat.push_back(Material::CreateUntracked(in_cap[2], c_uox()));
  SetInputInv(mat);

  mf_facility_->Tick();

  std::vector<double> cap;
  for (int i = 0; i < in_coms.size(); i++) {
    cap.push_back(in_cap[i] - 0.5 * in_frac[i]);
  }

  std::map<std::string, InvBuffer> streambuf = GetStreamBuffer();

  for (int i = 0; i < in_coms.size(); i++) {
    std::string name = "in_stream_" + std::to_string(i);
    double buf_size = in_cap[i];
    double buf_ratio = in_frac[i];
    double buf_inv = streambuf[name].quantity();

    // checking that each input buf was reduce of the correct amount
    // (constrained by the throughput"
    EXPECT_EQ(buf_size - 0.5 * buf_ratio, buf_inv)
        << " one (or more) input "
           "buffer inventory was not drawn from in the correct ratio.";
  }

  // output buffer size should be equal to the throuput size
  EXPECT_EQ(throughput, GetOutPutBuffer()->quantity())
      << " mixing was not "
         "correctly constrained by throughput.";
}

TEST_F(MixerTest, RequestStreamRecipes) {
  const double unit_cost_mod = cyclus::kDefaultUnitCostMod;
  const double equal_mixing_weight = 1.0;
  const double first_stream_buffer_capacity = 30.0;
  const double second_stream_buffer_capacity = 20.0;
  const double third_stream_buffer_capacity = 10.0;
  const double output_buffer_capacity = 50.0;
  SetIn_stream({{{"in_c1", unit_cost_mod}, {"in_c1_alternative", unit_cost_mod}},
                {{"in_c2", unit_cost_mod}},
                {{"in_c3", unit_cost_mod}}},
               {equal_mixing_weight, equal_mixing_weight, equal_mixing_weight},
               {first_stream_buffer_capacity, second_stream_buffer_capacity,
                third_stream_buffer_capacity});
  const cyclus::Composition::Ptr first_recipe = c_natu();
  const cyclus::Composition::Ptr third_recipe = c_uox();
  tc_.get()->AddRecipe("first_recipe", first_recipe);
  tc_.get()->AddRecipe("third_recipe", third_recipe);
  SetInputRecipes({"first_recipe", "", "third_recipe"});
  SetOutStream_capacity(output_buffer_capacity);
  mf_facility_->EnterNotify();

  const auto portfolios = mf_facility_->GetMatlRequests();
  ASSERT_EQ(3, portfolios.size());
  std::map<std::string, cyclus::Material::Ptr> targets;
  for (const auto& port : portfolios) {
    for (const auto* request : port->requests()) {
      EXPECT_DOUBLE_EQ(port->qty(), request->target()->quantity());
      targets.emplace(request->commodity(), request->target());
    }
  }

  ASSERT_EQ(4, targets.size());
  EXPECT_EQ(first_recipe, targets.at("in_c1")->comp());
  EXPECT_EQ(targets.at("in_c1"), targets.at("in_c1_alternative"));
  EXPECT_TRUE(targets.at("in_c2")->comp()->mass().empty());
  EXPECT_EQ(third_recipe, targets.at("in_c3")->comp());
  EXPECT_DOUBLE_EQ(first_stream_buffer_capacity, targets.at("in_c1")->quantity());
  EXPECT_DOUBLE_EQ(second_stream_buffer_capacity, targets.at("in_c2")->quantity());
  EXPECT_DOUBLE_EQ(third_stream_buffer_capacity, targets.at("in_c3")->quantity());
}

TEST_F(MixerTest, RejectsInputRecipeCountMismatch) {
  SetInputRecipes({"first_recipe"});
  EXPECT_THROW(mf_facility_->EnterNotify(), cyclus::ValidationError);
}

TEST_F(MixerTest, RejectsUnknownInputRecipe) {
  SetInputRecipes({"missing_recipe", "", ""});
  EXPECT_THROW(mf_facility_->EnterNotify(), cyclus::KeyError);
}

TEST(MixerTests, InputRecipesXML) {
  const int sim_duration_timesteps = 1;
  const double source_capacity = 1.0;
  const std::string config = R"(
    <in_streams>
      <stream>
        <info>
          <mixing_ratio>0.5</mixing_ratio>
          <buf_size>1</buf_size>
        </info>
        <commodities>
          <item>
            <commodity>with_recipe</commodity>
            <unit_cost_mod>0</unit_cost_mod>
          </item>
        </commodities>
      </stream>
      <stream>
        <info>
          <mixing_ratio>0.5</mixing_ratio>
          <buf_size>1</buf_size>
        </info>
        <commodities>
          <item>
            <commodity>without_recipe</commodity>
            <unit_cost_mod>0</unit_cost_mod>
          </item>
        </commodities>
      </stream>
    </in_streams>
    <in_recipes>
      <val>requested_recipe</val>
      <val/>
    </in_recipes>
    <out_commod>mixed</out_commod>
  )";
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Mixer"), config,
                      sim_duration_timesteps);
  const auto recipe = cyclus::Composition::CreateFromMass(
      {{pyne::nucname::id("c12"), 1.0}});
  sim.AddRecipe("requested_recipe", recipe);
  sim.AddRecipe("source_recipe", cyclus::Composition::CreateFromMass(
      {{pyne::nucname::id("o16"), 1.0}}));
  sim.AddSource("with_recipe").capacity(source_capacity).Finalize();
  sim.AddSource("without_recipe")
      .capacity(source_capacity)
      .recipe("source_recipe")
      .Finalize();
  sim.Run();

  const QueryResult transactions = sim.db().Query("Transactions", NULL);
  ASSERT_EQ(2, transactions.rows.size());
  std::vector<cyclus::Cond> conditions = {
      cyclus::Cond("Commodity", "==", std::string("with_recipe"))};
  QueryResult requested = sim.db().Query("Transactions", &conditions);
  ASSERT_EQ(1, requested.rows.size());
  const auto delivered = sim.GetMaterial(requested.GetVal<int>("ResourceId"));
  EXPECT_TRUE(cyclus::compmath::AlmostEq(recipe->mass(),
                                        delivered->comp()->mass(), cyclus::eps()));
}

// multiple input streams can be correctly requested and used as
//  material inventory.
TEST(MixerTests, MultipleFissStreams) {
  std::string config =
      "<in_streams>"
        "<stream>"
          "<info>"
            "<mixing_ratio>0.8</mixing_ratio>"
            "<buf_size>2.5</buf_size>"
          "</info>"
          "<commodities>"
            "<item>"
              "<commodity>stream1</commodity>"
              "<unit_cost_mod>0</unit_cost_mod>"
            "</item>"
          "</commodities>"
        "</stream>"
        "<stream>"
          "<info>"
            "<mixing_ratio>0.15</mixing_ratio>"
            "<buf_size>3</buf_size>"
          "</info>"
          "<commodities>"
            "<item>"
              "<commodity>stream2</commodity>"
              "<unit_cost_mod>0</unit_cost_mod>"
            "</item>"
          "</commodities>"
        "</stream>"
        "<stream>"
          "<info>"
            "<mixing_ratio>0.05</mixing_ratio>"
            "<buf_size>5</buf_size>"
          "</info>"
          "<commodities>"
            "<item>"
              "<commodity>stream3</commodity>"
              "<unit_cost_mod>0</unit_cost_mod>"
            "</item>"
          "</commodities>"
        "</stream>"
      "</in_streams>"
      "<out_commod>mixedstream</out_commod>"
      "<outputbuf_size>0</outputbuf_size>"
      "<throughput>0</throughput>";
  int simdur = 1;
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Mixer"), config, simdur);
  sim.AddSource("stream1").recipe("unatstream").capacity(1).Finalize();
  sim.AddSource("stream2").recipe("uoxstream").capacity(1).Finalize();
  sim.AddSource("stream3").recipe("pustream").capacity(1).Finalize();
  sim.AddRecipe("unatstream", c_natu());
  sim.AddRecipe("uoxstream", c_pustream());
  sim.AddRecipe("pustream", c_uox());
  int id = sim.Run();

  // Checking the number of transaction is as expected 3.
  QueryResult qr = sim.db().Query("Transactions", NULL);
  EXPECT_EQ(3, qr.rows.size());

  // Checking that all input stream get one transaction each.
  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("Commodity", "==", std::string("stream1")));
  qr = sim.db().Query("Transactions", &conds);
  EXPECT_EQ(1, qr.rows.size());

  conds[0] = cyclus::Cond("Commodity", "==", std::string("stream2"));
  qr = sim.db().Query("Transactions", &conds);
  EXPECT_EQ(1, qr.rows.size());

  conds[0] = cyclus::Cond("Commodity", "==", std::string("stream3"));
  qr = sim.db().Query("Transactions", &conds);
  EXPECT_EQ(1, qr.rows.size());
}

// Use two equal-price suppliers to verify that Mixer's request modifier can
// decide which feed it buys. Deliver a smaller, higher-priced lot on a later
// timestep to create a second batch with a different carried value. Delay the
// sink until both batches accumulate so the shipment price has to account for
// the mass and value of both batches plus the mixing cost. With just one batch,
// pricing the whole shipment from the oldest batch would also pass.
TEST(MixerTests, CompleteMixingProcess) {
  // Mixer settings and the quantities it will produce.
  const double preferred_feed_modifier = -3.0;
  const double mixing_unit_cost = 4.0;
  const double stream_mixing_ratio = 0.5;
  const double first_batch_quantity = 4.0;
  const double second_batch_quantity = 2.0;
  const double stream_buffer_capacity =
      first_batch_quantity * stream_mixing_ratio;

  // Source commodities, price, and deployment timing.
  const std::string backup_commodity = "backup_feed";
  const std::string preferred_commodity = "preferred_feed";
  const std::string second_stream_commodity = "second_feed";
  const double premium_feed_unit_cost = 3.0;
  const double premium_feed_quantity =
      second_batch_quantity * stream_mixing_ratio;
  const int first_feed_timestep = 0;
  const int premium_feed_timestep = 1;
  const int feed_source_lifetime_timesteps = 1;

  // The sink buys the accumulated output in one shipment.
  const std::string output_commodity = "mixedstream";
  const double shipment_quantity = first_batch_quantity + second_batch_quantity;
  const int shipment_timestep = 2;
  const int sim_duration_timesteps = shipment_timestep + 1;

  // Only the first stream has competing commodities. Both streams contribute
  // half of each batch.
  std::ostringstream config;
  config << "<in_streams>"
        "<stream>"
          "<info>"
            "<mixing_ratio>" << stream_mixing_ratio << "</mixing_ratio>"
            "<buf_size>" << stream_buffer_capacity << "</buf_size>"
          "</info>"
          "<commodities>"
            "<item>"
              "<commodity>" << backup_commodity << "</commodity>"
              "<unit_cost_mod>0</unit_cost_mod>"
            "</item>"
            "<item>"
              "<commodity>" << preferred_commodity << "</commodity>"
              "<unit_cost_mod>" << preferred_feed_modifier << "</unit_cost_mod>"
            "</item>"
          "</commodities>"
        "</stream>"
        "<stream>"
          "<info>"
            "<mixing_ratio>" << stream_mixing_ratio << "</mixing_ratio>"
            "<buf_size>" << stream_buffer_capacity << "</buf_size>"
          "</info>"
          "<commodities>"
            "<item>"
              "<commodity>" << second_stream_commodity << "</commodity>"
              "<unit_cost_mod>0</unit_cost_mod>"
            "</item>"
          "</commodities>"
        "</stream>"
      "</in_streams>"
      "<out_commod>" << output_commodity << "</out_commod>"
      "<out_buf_size>" << shipment_quantity << "</out_buf_size>"
      "<throughput>" << first_batch_quantity << "</throughput>"
      "<unit_cost>" << mixing_unit_cost << "</unit_cost>";
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Mixer"), config.str(),
                      sim_duration_timesteps);
  sim.AddRecipe("first_stream_recipe", c_natu());
  sim.AddRecipe("second_stream_recipe", c_uox());

  // The first two suppliers compete at the same price, so the modifier
  // determines which one fills the first stream.
  sim.AddSource(backup_commodity)
      .recipe("first_stream_recipe")
      .capacity(stream_buffer_capacity)
      .lifetime(feed_source_lifetime_timesteps)
      .Finalize();
  sim.AddSource(preferred_commodity)
      .recipe("first_stream_recipe")
      .capacity(stream_buffer_capacity)
      .lifetime(feed_source_lifetime_timesteps)
      .Finalize();

  // Replace both initial suppliers with a smaller, higher-priced supply on
  // the preferred commodity for the second batch.
  sim.AddSource(preferred_commodity)
      .recipe("first_stream_recipe")
      .capacity(premium_feed_quantity)
      .unit_cost(premium_feed_unit_cost)
      .start(premium_feed_timestep)
      .lifetime(feed_source_lifetime_timesteps)
      .Finalize();

  // Supply the second stream at the default price throughout the simulation.
  sim.AddSource(second_stream_commodity)
      .recipe("second_stream_recipe")
      .capacity(stream_buffer_capacity)
      .Finalize();

  // Keep both batches in inventory until the sink arrives.
  sim.AddSink(output_commodity).start(shipment_timestep).Finalize();
  const int mixer_id = sim.Run();

  const auto feed_trades = [&sim, mixer_id](
      const std::string& commodity, int timestep) {
    std::vector<cyclus::Cond> conditions = {
        cyclus::Cond("ReceiverId", "==", mixer_id),
        cyclus::Cond("Commodity", "==", commodity),
        cyclus::Cond("Time", "==", timestep)};
    return sim.db().Query("Transactions", &conditions);
  };

  // The modifier lowers the arc cost while the supplier's price stays at the
  // default. The preferred supplier fills the stream and the backup sells none.
  QueryResult incoming = feed_trades(preferred_commodity, first_feed_timestep);
  ASSERT_EQ(1, incoming.rows.size());
  EXPECT_DOUBLE_EQ(cyclus::kDefaultUnitCost, incoming.GetVal<double>("UnitCost"));
  EXPECT_DOUBLE_EQ(preferred_feed_modifier,
                   incoming.GetVal<double>("UnitCostMod"));
  EXPECT_DOUBLE_EQ(cyclus::kDefaultUnitCost + preferred_feed_modifier,
                   incoming.GetVal<double>("ArcCost"));
  const auto feed = sim.GetMaterial(incoming.GetVal<int>("ResourceId"));
  EXPECT_DOUBLE_EQ(stream_buffer_capacity, feed->quantity());
  EXPECT_TRUE(feed_trades(backup_commodity, first_feed_timestep).rows.empty());

  // Verify the second batch's smaller purchase at the higher supplier price.
  QueryResult premium_trade =
      feed_trades(preferred_commodity, premium_feed_timestep);
  ASSERT_EQ(1, premium_trade.rows.size());
  EXPECT_DOUBLE_EQ(premium_feed_unit_cost,
                   premium_trade.GetVal<double>("UnitCost"));
  const auto premium_feed =
      sim.GetMaterial(premium_trade.GetVal<int>("ResourceId"));
  EXPECT_DOUBLE_EQ(premium_feed_quantity, premium_feed->quantity());

  // Both batches should leave in one sale, after the sink arrives.
  std::vector<cyclus::Cond> outgoing_conditions = {
      cyclus::Cond("SenderId", "==", mixer_id),
      cyclus::Cond("Commodity", "==", output_commodity)};
  QueryResult outgoing = sim.db().Query("Transactions", &outgoing_conditions);
  ASSERT_EQ(1, outgoing.rows.size());
  EXPECT_EQ(shipment_timestep, outgoing.GetVal<int>("Time"));

  // Weight the default and premium feed prices by their shares of the shipment,
  // then add the mixing cost per kg. The modifier affects trade selection only.
  const double default_feed_quantity =
      shipment_quantity - premium_feed_quantity;
  const double total_feed_value =
      default_feed_quantity * cyclus::kDefaultUnitCost +
      premium_feed_quantity * premium_feed_unit_cost;
  const double expected_output_unit_cost =
      total_feed_value / shipment_quantity + mixing_unit_cost;
  EXPECT_DOUBLE_EQ(expected_output_unit_cost,
                   outgoing.GetVal<double>("UnitCost"));
  EXPECT_DOUBLE_EQ(cyclus::kDefaultUnitCostMod,
                   outgoing.GetVal<double>("UnitCostMod"));
  EXPECT_DOUBLE_EQ(expected_output_unit_cost, outgoing.GetVal<double>("ArcCost"));
  const auto mixed = sim.GetMaterial(outgoing.GetVal<int>("ResourceId"));
  EXPECT_DOUBLE_EQ(shipment_quantity, mixed->quantity());
}

TEST(MixerTests, PositionInitialize) {
  std::string config =
      "<in_streams>"
        "<stream>"
          "<info>"
            "<mixing_ratio>0.8</mixing_ratio>"
            "<buf_size>2.5</buf_size>"
          "</info>"
          "<commodities>"
            "<item>"
              "<commodity>stream1</commodity>"
              "<unit_cost_mod>0</unit_cost_mod>"
            "</item>"
          "</commodities>"
        "</stream>"
        "<stream>"
          "<info>"
            "<mixing_ratio>0.15</mixing_ratio>"
            "<buf_size>3</buf_size>"
          "</info>"
          "<commodities>"
            "<item>"
              "<commodity>stream2</commodity>"
              "<unit_cost_mod>0</unit_cost_mod>"
            "</item>"
          "</commodities>"
        "</stream>"
        "<stream>"
          "<info>"
            "<mixing_ratio>0.05</mixing_ratio>"
            "<buf_size>5</buf_size>"
          "</info>"
          "<commodities>"
            "<item>"
              "<commodity>stream3</commodity>"
              "<unit_cost_mod>0</unit_cost_mod>"
            "</item>"
          "</commodities>"
        "</stream>"
      "</in_streams>"
      "<out_commod>mixedstream</out_commod>"
      "<outputbuf_size>0</outputbuf_size>"
      "<throughput>0</throughput>";
  int simdur = 1;
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Mixer"), config, simdur);
  sim.AddSource("stream1").recipe("unatstream").capacity(1).Finalize();
  sim.AddSource("stream2").recipe("uoxstream").capacity(1).Finalize();
  sim.AddSource("stream3").recipe("pustream").capacity(1).Finalize();
  sim.AddRecipe("unatstream", c_natu());
  sim.AddRecipe("uoxstream", c_pustream());
  sim.AddRecipe("pustream", c_uox());
  int id = sim.Run();

  QueryResult qr = sim.db().Query("AgentPosition", NULL);
  EXPECT_EQ(qr.GetVal<double>("Latitude"), 0.0);
  EXPECT_EQ(qr.GetVal<double>("Longitude"), 0.0);
}

}  // namespace cycamore
