#include <gtest/gtest.h>

#include <sstream>

#include "storage_tests.h"
#include "xml_parser.h"

namespace cycamore {

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void StorageTest::SetUp() {
  src_facility_ = new Storage(tc_.get());
  InitParameters();
  SetUpStorage();
}

void StorageTest::TearDown() {
  delete src_facility_;
}

void StorageTest::InitParameters(){
  in_r1 = "in_r1";
  in_c1.push_back("in_c1");
  out_c1.push_back("out_c1");
  residence_time = 10;
  max_inv_size = 200;
  throughput = 20;
  discrete_handling = 0;
  package = "foo";
  // Active period longer than any of the residence time related-tests needs


  cyclus::CompMap v;
  v[922350000] = 1;
  v[922380000] = 2;
  cyclus::Composition::Ptr recipe = cyclus::Composition::CreateFromAtom(v);
  tc_.get()->AddRecipe(in_r1, recipe);
}

void StorageTest::SetUpStorage(){
  src_facility_->in_recipe = in_r1;
  src_facility_->in_commods = in_c1;
  src_facility_->out_commods = out_c1;
  src_facility_->residence_time = residence_time;
  src_facility_->max_inv_size = max_inv_size;
  src_facility_->inventory_tracker.set_capacity(max_inv_size);
  src_facility_->throughput = throughput;
  src_facility_->discrete_handling = discrete_handling;
  src_facility_->package = package;
}

void StorageTest::TestInitState(Storage* fac){
  EXPECT_EQ(residence_time, fac->residence_time);
  EXPECT_EQ(max_inv_size, fac->max_inv_size);
  EXPECT_EQ(throughput, fac->throughput);
  EXPECT_EQ(in_r1, fac->in_recipe);
  EXPECT_EQ(package, fac->package);
}

void StorageTest::TestAddMat(Storage* fac,
    cyclus::Material::Ptr mat){
  double amt = mat->quantity();
  double before = fac->inventory.quantity();
  fac->AddMat_(mat);
  double after = fac->inventory.quantity();
  EXPECT_EQ(amt, after - before);
}

void StorageTest::TestBuffers(Storage* fac, double inv,
    double proc, double ready, double stocks){
  double t = tc_.get()->time();

  EXPECT_EQ(inv, fac->inventory.quantity());
  EXPECT_EQ(proc, fac->processing.quantity());
  EXPECT_EQ(stocks, fac->stocks.quantity());
  EXPECT_EQ(ready, fac->ready.quantity());
}

void StorageTest::TestStocks(Storage* fac, cyclus::CompMap v){

  cyclus::toolkit::ResBuf<cyclus::Material>* buffer = &fac->stocks;
  Material::Ptr final_mat = cyclus::ResCast<Material>(buffer->PopBack());
  cyclus::CompMap final_comp = final_mat->comp()->atom();
  EXPECT_EQ(final_comp,v);

}

void StorageTest::TestCurrentCap(Storage* fac, double inv){

  EXPECT_EQ(inv, fac->current_capacity());
}

double StorageTest::GetUnitCost(Storage* fac) {
  return fac->unit_cost;
}

void StorageTest::TestReadyTime(Storage* fac, int t){

  EXPECT_EQ(t, fac->ready_time());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(StorageTest, clone) {
  Storage* cloned_fac =
      dynamic_cast<Storage*> (src_facility_->Clone());
  TestInitState(cloned_fac);
  delete cloned_fac;

  // XML-configured costs and modifiers must also survive cloning.
  const std::vector<double> expected_cost_mods = {4.0, 5.0};
  const double expected_unit_cost = 7.0;
  const int sim_dur = 1;
  std::stringstream config;
  config << "<in_commods>"
           << "<val>in1</val>"
           << "<val>in2</val>"
         << "</in_commods>"
         << "<unit_cost_mods>"
           << "<val>" << expected_cost_mods[0] << "</val>"
           << "<val>" << expected_cost_mods[1] << "</val>"
         << "</unit_cost_mods>"
         << "<out_commods>"
           << "<val>out</val>"
         << "</out_commods>"
         << "<unit_cost>" << expected_unit_cost << "</unit_cost>";
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Storage"), config.str(),
                      sim_dur);

  ASSERT_NO_THROW(sim.Run());
  Storage* storage = dynamic_cast<Storage*>(sim.agent);
  ASSERT_NE(nullptr, storage);
  Storage* clone = dynamic_cast<Storage*>(storage->Clone());
  ASSERT_NE(nullptr, clone);
  EXPECT_EQ(expected_cost_mods, storage->unit_cost_modifiers());
  EXPECT_DOUBLE_EQ(expected_unit_cost, GetUnitCost(storage));
  EXPECT_EQ(storage->unit_cost_modifiers(), clone->unit_cost_modifiers());
  EXPECT_DOUBLE_EQ(GetUnitCost(storage), GetUnitCost(clone));
  delete clone;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(StorageTest, InitialState) {
  // Test things about the initial state of the facility here
  TestInitState(src_facility_);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(StorageTest, CurrentCapacity){
  TestCurrentCap(src_facility_,max_inv_size);
  max_inv_size = cyclus::CY_LARGE_DOUBLE;
  SetUpStorage();
  TestInitState(src_facility_);
  TestCurrentCap(src_facility_, max_inv_size);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(StorageTest, Print) {
  EXPECT_NO_THROW(std::string s = src_facility_->str());
  // Test Storage specific aspects of the print method here
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(StorageTest, AddMats) {
  double cap = max_inv_size;
  cyclus::Material::Ptr mat = cyclus::NewBlankMaterial(0.5*cap);
  TestAddMat(src_facility_, mat);

  cyclus::Composition::Ptr rec = tc_.get()->GetRecipe(in_r1);
  cyclus::Material::Ptr recmat = cyclus::Material::CreateUntracked(0.5*cap, rec);
  TestAddMat(src_facility_, recmat);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(StorageTest, Tick) {
  ASSERT_NO_THROW(src_facility_->Tick());
  // Test Storage specific behaviors of the Tick function here
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(StorageTest, Tock) {

  // initially, nothing in the buffers
  TestBuffers(src_facility_,0,0,0,0);

  double cap = throughput;
  cyclus::Composition::Ptr rec = tc_.get()->GetRecipe(in_r1);
  cyclus::Material::Ptr mat = cyclus::Material::CreateUntracked(cap, rec);
  TestAddMat(src_facility_, mat);

  // affter add, the inventory has the material
  TestBuffers(src_facility_,cap,0,0,0);

  EXPECT_NO_THROW(src_facility_->Tock());

  // after tock, the processing buffer has the material
  TestBuffers(src_facility_,0,cap,0,0);

  EXPECT_EQ(0, tc_.get()->time());
  for( int i = 1; i < residence_time-1; ++i){
    tc_.get()->time(i);
    EXPECT_NO_THROW(src_facility_->Tock());
    TestBuffers(src_facility_,0,cap,0,0);
  }

  tc_.get()->time(residence_time);
  EXPECT_EQ(residence_time, tc_.get()->time());
  TestReadyTime(src_facility_,0);
  src_facility_->Tock();
  TestBuffers(src_facility_,0,0,0,cap);

  tc_.get()->time(residence_time+1);
  TestReadyTime(src_facility_,1);
  src_facility_->Tock();
  TestBuffers(src_facility_,0,0,0,cap);

}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(StorageTest, NoProcessTime) {
  // tests what happens when the process time is zero
  residence_time = 0;
  SetUpStorage();
  EXPECT_EQ(0, residence_time);

  double cap = throughput;
  cyclus::Composition::Ptr rec = tc_.get()->GetRecipe(in_r1);
  cyclus::Material::Ptr mat = cyclus::Material::CreateUntracked(cap, rec);
  TestAddMat(src_facility_, mat);

  // affter add, the inventory has the material
  TestBuffers(src_facility_,cap,0,0,0);

  EXPECT_NO_THROW(src_facility_->Tock());

  // affter tock, the stocks have the material
  TestBuffers(src_facility_,0,0,0,cap);
}

TEST_F(StorageTest, NoConvert) {
// Make sure no conversion occurs
  double cap = throughput;
  cyclus::Composition::Ptr rec = tc_.get()->GetRecipe(in_r1);
  cyclus::Material::Ptr mat = cyclus::Material::CreateUntracked(cap, rec);
  TestAddMat(src_facility_, mat);

  EXPECT_NO_THROW(src_facility_->Tock());

  tc_.get()->time(residence_time);
  TestReadyTime(src_facility_,0);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,0,0,cap);
  cyclus::CompMap in_rec;
  in_rec[922350000] = 1;
  in_rec[922380000] = 2;
  TestStocks(src_facility_,in_rec);
}

TEST_F(StorageTest, MultipleSmallBatches) {
  // Add first small batch
  double cap = throughput;
  cyclus::Composition::Ptr rec = tc_.get()->GetRecipe(in_r1);
  cyclus::Material::Ptr mat = cyclus::Material::CreateUntracked(0.2*cap, rec);
  TestAddMat(src_facility_, mat);

  // After add, material is in inventory
  TestBuffers(src_facility_,0.2*cap,0,0,0);

  // Move first batch into processing
  src_facility_->Tock();
  TestBuffers(src_facility_,0,0.2*cap,0,0);

  // Add second small batch
  tc_.get()->time(2);
  src_facility_->Tock();
  cyclus::Material::Ptr mat1 = cyclus::Material::CreateUntracked(0.3*cap, rec);
  TestAddMat(src_facility_,mat1);
  TestBuffers(src_facility_,0.3*cap,0.2*cap,0,0);

  // Move second batch into processing
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,0.5*cap,0,0);

  // Move first batch to stocks
  tc_.get()->time(residence_time);
  TestReadyTime(src_facility_,0);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,0.3*cap,0,0.2*cap);

  tc_.get()->time(residence_time+2);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,0,0,0.5*cap);
}

TEST_F(StorageTest, ChangeCapacity) {
  // src_facility_->discrete_handling_(0);
  max_inv_size = 10000;
  // Set throughput, add first batch
  throughput = 300;
  SetUpStorage();
  double cap1 = throughput;
  cyclus::Composition::Ptr rec = tc_.get()->GetRecipe(in_r1);
  cyclus::Material::Ptr mat1 = cyclus::Material::CreateUntracked(cap1, rec);
  TestAddMat(src_facility_, mat1);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,cap1,0,0);

  // Increase throughput, add second and third batches
  tc_.get()->time(2);
  throughput = 500;
  SetUpStorage();
  double cap2 = throughput;
  cyclus::Material::Ptr mat2 = cyclus::Material::CreateUntracked(cap2,rec);
  TestAddMat(src_facility_, mat2);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,cap2+cap1,0,0);
  tc_.get()->time(3);
  cyclus::Material::Ptr mat3 = cyclus::Material::CreateUntracked(cap2,rec);
  TestAddMat(src_facility_, mat3);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,cap2*2+cap1,0,0);

  // Move first batch to stocks
  tc_.get()->time(residence_time);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,2*cap2,0,cap1);

  // Decrease throughput and move portion of second batch to stocks
  throughput = 400;
  SetUpStorage();
  tc_.get()->time(residence_time+2);
  EXPECT_EQ(400, throughput);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,cap2,100,cap1+400);

  // Continue to move second batch // and portion of third
  tc_.get()->time(residence_time+3);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,0,200,cap1+cap2+300);

  // Move remainder of third batch
  tc_.get()->time(residence_time+4);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,0,0,cap1+cap2+cap2);

}

TEST_F(StorageTest, TwoBatchSameTime) {
  // Add first small batch
  double cap = throughput;
  cyclus::Composition::Ptr rec = tc_.get()->GetRecipe(in_r1);
  cyclus::Material::Ptr mat = cyclus::Material::CreateUntracked(0.2*cap, rec);
  TestAddMat(src_facility_, mat);

  // After add, material is in inventory
  TestBuffers(src_facility_,0.2*cap,0,0,0);
  cyclus::Material::Ptr mat1 = cyclus::Material::CreateUntracked(0.2*cap, rec);
  TestAddMat(src_facility_, mat1);
  TestBuffers(src_facility_,0.4*cap,0,0,0);

  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,0.4*cap,0,0);

  // Move material to stocks
  tc_.get()->time(residence_time);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,0,0,0.4*cap);
}

TEST_F(StorageTest,ChangeProcessTime){
  // Initialize process time variable and add first batch
  int proc_time1 = residence_time;
  double cap = throughput;
  cyclus::Composition::Ptr rec = tc_.get()->GetRecipe(in_r1);
  cyclus::Material::Ptr mat = cyclus::Material::CreateUntracked(cap, rec);
  TestAddMat(src_facility_, mat);
  TestBuffers(src_facility_,cap,0,0,0);

  // Move material to processing
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,cap,0,0);

  // Add second batch
  cyclus::Material::Ptr mat1 = cyclus::Material::CreateUntracked(cap,rec);
  tc_.get()->time(8);
  TestAddMat(src_facility_,mat1);
  TestBuffers(src_facility_,cap,cap,0,0);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,2*cap,0,0);

  // Increase process time
  residence_time = proc_time1+5;
  SetUpStorage();
  // src_facility_->residence_time = proc_time1+5;
  EXPECT_EQ(residence_time,proc_time1+5);
  EXPECT_EQ(residence_time,15);
  int proc_time2 = residence_time;

  // Make sure material doesn't move before new process time
  for( int i=proc_time1; i < proc_time2 - 1; ++i){
  tc_.get()->time(i);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,2*cap,0,0);
  }

  // Move first batch to stocks
  tc_.get()->time(proc_time2);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,cap,0,cap);

  // Decrease process time
  residence_time = proc_time2-3;
  SetUpStorage();
  int proc_time3 = residence_time;

  // Move second batch to stocks
  tc_.get()->time(proc_time3 +8);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,0,0,2*cap);

}

TEST_F(StorageTest,DifferentRecipe){
  // Initialize material with different recipe than in_recipe
  double cap = throughput;
  cyclus::CompMap v;
  v[922350000] = 3;
  v[922380000] = 1;
  cyclus::Composition::Ptr rec = cyclus::Composition::CreateFromAtom(v);
  cyclus::Material::Ptr mat = cyclus::Material::CreateUntracked(cap, rec);

  // Move material through the facility
  TestAddMat(src_facility_, mat);
  TestBuffers(src_facility_,cap,0,0,0);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,cap,0,0);
  tc_.get()->time(residence_time);
  EXPECT_NO_THROW(src_facility_->Tock());
  TestBuffers(src_facility_,0,0,0,cap);
  TestStocks(src_facility_, v);
}

TEST_F(StorageTest, BehaviorTest) {
  const std::string input_commodity = "spent_fuel";
  const std::string output_commodity = "dry_spent";
  const double storage_unit_cost = 4.0;
  const double inventory_capacity = 10.0;
  const int sim_duration = 3;
  std::stringstream config;
  config << "<in_commods>"
           << "<val>" << input_commodity << "</val>"
         << "</in_commods>"
         << "<out_commods>"
           << "<val>" << output_commodity << "</val>"
         << "</out_commods>"
         << "<residence_time>1</residence_time>"
         << "<max_inv_size>" << inventory_capacity << "</max_inv_size>"
         << "<unit_cost>" << storage_unit_cost << "</unit_cost>";
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Storage"), config.str(),
                      sim_duration);
  sim.AddSource(input_commodity).Finalize();
  sim.AddSink(output_commodity).Finalize();
  int agent_id = sim.Run();

  std::vector<cyclus::Cond> conditions;
  conditions.push_back(cyclus::Cond("SenderId", "==", agent_id));
  auto outgoing = sim.db().Query("Transactions", &conditions);
  ASSERT_EQ(1, outgoing.rows.size());
  EXPECT_EQ(output_commodity, outgoing.GetVal<std::string>("Commodity", 0));
  EXPECT_DOUBLE_EQ(storage_unit_cost + cyclus::kDefaultUnitCost,
                   outgoing.GetVal<double>("UnitCost", 0));
}

TEST_F(StorageTest, UnitCostModsSelectCommodity) {
  const std::string higher_cost_commod = "higher_cost";
  const std::string lower_cost_commod = "lower_cost";
  const double higher_cost_modifier = 10.0;
  const double lower_cost_modifier = -2.0;
  const double max_inv_size = 1.0;
  const int sim_dur = 1;
  std::stringstream config;
  config << "<in_commods>"
           << "<val>" << higher_cost_commod << "</val>"
           << "<val>" << lower_cost_commod << "</val>"
         << "</in_commods>"
         << "<unit_cost_mods>"
           << "<val>" << higher_cost_modifier << "</val>"
           << "<val>" << lower_cost_modifier << "</val>"
         << "</unit_cost_mods>"
         << "<out_commods>"
           << "<val>out</val>"
         << "</out_commods>"
         << "<max_inv_size>" << max_inv_size << "</max_inv_size>";
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Storage"), config.str(),
                      sim_dur);
  sim.AddSource(higher_cost_commod).capacity(max_inv_size).Finalize();
  sim.AddSource(lower_cost_commod).capacity(max_inv_size).Finalize();

  int id = sim.Run();
  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("ReceiverId", "==", id));
  cyclus::QueryResult qr = sim.db().Query("Transactions", &conds);
  ASSERT_EQ(1, qr.rows.size());
  EXPECT_EQ(lower_cost_commod, qr.GetVal<std::string>("Commodity", 0));
  EXPECT_DOUBLE_EQ(lower_cost_modifier, qr.GetVal<double>("UnitCostMod", 0));
  EXPECT_DOUBLE_EQ(qr.GetVal<double>("UnitCost", 0) + lower_cost_modifier,
                   qr.GetVal<double>("ArcCost", 0));
}

TEST_F(StorageTest, UnitCostInputValidation) {
  const std::string base_config =
      "<in_commods>"
        "<val>feed</val>"
      "</in_commods>"
      "<out_commods>"
        "<val>product</val>"
      "</out_commods>"
      "<unit_cost_mods>"
        "<val>-2</val>"
      "</unit_cost_mods>";
  auto validate = [&](const std::string& config) {
    std::stringstream schema;
    schema << "<element xmlns=\"http://relaxng.org/ns/structure/1.0\" "
           << "xmlns:a=\"http://relaxng.org/ns/annotation/1.0\" "
           << "datatypeLibrary=\"http://www.w3.org/2001/XMLSchema-datatypes\" "
           << "name=\"config\">"
           << src_facility_->schema()
           << "</element>";
    std::stringstream xml;
    xml << "<config>" << config << "</config>";
    cyclus::XMLParser parser;
    parser.Init(xml);
    parser.Validate(schema);
  };

  EXPECT_NO_THROW(validate(base_config));
  const std::vector<std::string> valid_costs = {"0", "4"};
  for (const auto& value : valid_costs) {
    SCOPED_TRACE(value);
    EXPECT_NO_THROW(validate(base_config + "<unit_cost>" + value + "</unit_cost>"));
  }
  const std::vector<std::string> invalid_costs = {"-1", "NaN", "INF", "-INF", "1e300"};
  for (const auto& value : invalid_costs) {
    SCOPED_TRACE(value);
    EXPECT_THROW(validate(base_config + "<unit_cost>" + value + "</unit_cost>"),
                 cyclus::ValidationError);
  }
}

TEST_F(StorageTest, UnitCostModsSizeMismatch) {
  std::string config =
      "<in_commods>"
        "<val>in1</val>"
        "<val>in2</val>"
      "</in_commods>"
      "<unit_cost_mods>"
        "<val>1</val>"
      "</unit_cost_mods>"
      "<out_commods>"
        "<val>out</val>"
      "</out_commods>";
  const int sim_dur = 1;
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Storage"), config, sim_dur);

  EXPECT_THROW(sim.Run(), cyclus::ValueError);
}

TEST_F(StorageTest, MultipleCommods){
  // Verify Storage accepting Multiple Commods

  std::string config =
    "<in_commods>"
      "<val>spent_fuel</val>"
      "<val>spent_fuel2</val>"
    "</in_commods>"
    "<unit_cost_mods>"
      "<val>1</val>"
      "<val>1</val>"
    "</unit_cost_mods>"
    "<out_commods>"
      "<val>dry_spent</val>"
    "</out_commods>"
    "<max_inv_size>10</max_inv_size>";

  int simdur = 2;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").capacity(5).Finalize();
  sim.AddSource("spent_fuel2").capacity(5).Finalize();
  sim.AddSink("dry_spent").Finalize();

  int id = sim.Run();

  // return all transactions where our sstorage facility is the acceptor
  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("Commodity", "==", std::string("spent_fuel")));
  cyclus::QueryResult qr = sim.db().Query("Transactions", &conds);
  int n_trans = qr.rows.size();
  EXPECT_EQ(1, n_trans) << "expected 1 transactions, got " << n_trans;

  std::vector<cyclus::Cond> conds2;
  conds2.push_back(cyclus::Cond("Commodity", "==", std::string("spent_fuel2")));
  cyclus::QueryResult qr2 = sim.db().Query("Transactions", &conds2);
  int n_trans2 = qr2.rows.size();
  EXPECT_EQ(1, n_trans2) << "expected 1 transactions, got " << n_trans;
}


// Should get one transaction in a 2 step simulation when agent is active for
// one step and dormant for one step
TEST_F(StorageTest, ActiveDormant){
  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <throughput>1</throughput>"
    "   <active_buying_val>1</active_buying_val>"
    "   <dormant_buying_val>1</dormant_buying_val>";

  int simdur = 2;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").capacity(5).Finalize();
  sim.AddSink("dry_spent").Finalize();

  int id = sim.Run();

  // return all transactions where our storage facility is the acceptor
  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("Commodity", "==", std::string("spent_fuel")));
  cyclus::QueryResult qr = sim.db().Query("Transactions", &conds);
  int n_trans = qr.rows.size();
  EXPECT_EQ(1, n_trans) << "expected 1 transactions, got " << n_trans;
 }

  // Should get two transactions in a 2 step simulation when there is no 
  // dormant period, i.e. agent is always active
TEST_F(StorageTest, NoDormant){
  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <throughput>1</throughput>"
    "   <active_buying_frequency_type>Fixed</active_buying_frequency_type>"
    "   <active_buying_val>1</active_buying_val>"
    "   <dormant_buying_frequency_type>Fixed</dormant_buying_frequency_type>"
    "   <dormant_buying_val>-1</dormant_buying_val>";

  int simdur = 3;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").capacity(5).Finalize();
  sim.AddSink("dry_spent").Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("Commodity", "==", std::string("spent_fuel")));
  cyclus::QueryResult qr = sim.db().Query("Transactions", &conds);
  int n_trans = qr.rows.size();
  EXPECT_EQ(3, n_trans) << "expected 3 transactions, got " << n_trans;
 }

TEST_F(StorageTest, UniformActiveNormalDormant){
  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <throughput>1</throughput>"
    "   <active_buying_frequency_type>Uniform</active_buying_frequency_type>"
    "   <active_buying_min>2</active_buying_min>"
    "   <active_buying_max>3</active_buying_max>"
    "   <dormant_buying_frequency_type>Normal</dormant_buying_frequency_type>"
    "   <dormant_buying_mean>5</dormant_buying_mean>"
    "   <dormant_buying_stddev>1</dormant_buying_stddev>";

  int simdur = 20;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").capacity(5).Finalize();
  sim.AddSink("dry_spent").Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("Commodity", "==", std::string("spent_fuel")));
  cyclus::QueryResult qr = sim.db().Query("Transactions", &conds);
  // confirm that transactions are only occurring during active periods
  // first cycle includes time steps 0 and 1
  EXPECT_EQ(0, qr.GetVal<int>("Time", 0));
  EXPECT_EQ(1, qr.GetVal<int>("Time", 1));
  // second cycle (lines 2, 3 and 4) includes time steps 7, 8, and 9
  EXPECT_EQ(7, qr.GetVal<int>("Time", 2));
  EXPECT_EQ(8, qr.GetVal<int>("Time", 3));
  EXPECT_EQ(9, qr.GetVal<int>("Time", 4));
}

TEST_F(StorageTest, BinomialActiveDormant) {
  std::string config =
  "   <in_commods> <val>commod</val> </in_commods> "
  "   <out_commods> <val>commod1</val> </out_commods> "
  "   <throughput>1</throughput>"
  "   <active_buying_frequency_type>Binomial</active_buying_frequency_type>"
  "   <active_buying_end_probability>0.2</active_buying_end_probability>"
  "   <dormant_buying_frequency_type>Binomial</dormant_buying_frequency_type>"
  "   <dormant_buying_end_probability>0.3</dormant_buying_end_probability>";

  int simdur = 30;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);
  sim.AddSource("commod").capacity(5).Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("Commodity", "==", std::string("commod")));
  cyclus::QueryResult qr = sim.db().Query("Transactions", &conds);
  // confirm that transactions are only occurring during active periods
  // first active length = 7
  EXPECT_EQ(0, qr.GetVal<int>("Time", 0));
  EXPECT_EQ(1, qr.GetVal<int>("Time", 1));
  // ... end of active
  EXPECT_EQ(6, qr.GetVal<int>("Time", 6));
  // transactions resume at time 10
  EXPECT_EQ(10, qr.GetVal<int>("Time", 7));
}

TEST_F(StorageTest, DisruptionActiveDormant) {
  std::string config =
  "    <in_commods><val>commod</val></in_commods>"
  "    <out_commods><val>commod1</val></out_commods>"
  "    <throughput>1</throughput>"
  "    <active_buying_frequency_type>FixedWithDisruption</active_buying_frequency_type>"
  "    <active_buying_disruption_probability>0.4</active_buying_disruption_probability>"
  "    <active_buying_val>2</active_buying_val>"
  "    <active_buying_disruption>5</active_buying_disruption>"
  "    <dormant_buying_frequency_type>FixedWithDisruption</dormant_buying_frequency_type>"
  "    <dormant_buying_disruption_probability>0.5</dormant_buying_disruption_probability>"
  "    <dormant_buying_val>1</dormant_buying_val>"
  "    <dormant_buying_disruption>10</dormant_buying_disruption>";

  int simdur = 50;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);
  sim.AddSource("commod").capacity(5).Finalize();
  int id = sim.Run();

  cyclus::QueryResult qr = sim.db().Query("Transactions", NULL);
  // confirm that transactions are only occurring during active periods
  // first active length = 5 (disrupted)
  EXPECT_EQ(0, qr.GetVal<int>("Time", 0));
  EXPECT_EQ(1, qr.GetVal<int>("Time", 1)); // ... end of active
  
  // first dormant length = 1 (not disrupted)
  // second active length = 2 (not disrupted)
  EXPECT_EQ(3, qr.GetVal<int>("Time", 2)); // ... end of dormant
  EXPECT_EQ(4, qr.GetVal<int>("Time", 3));
  
  // second dormant length = 10 (disrupted)
  // third active length = 2 (not disrupted)
  EXPECT_EQ(15, qr.GetVal<int>("Time", 4)); // ... end of second active
}

TEST_F(StorageTest, FixedBuyingSize){
  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <throughput>1</throughput>"
    "   <buying_size_type>Fixed</buying_size_type>"
    "   <buying_size_val>0.5</buying_size_val>";

  int simdur = 2;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").Finalize();
  int id = sim.Run();

  cyclus::QueryResult qr = sim.db().Query("Resources", NULL);
  EXPECT_NEAR(0.5, qr.GetVal<double>("Quantity", 0), 0.00001);
  EXPECT_NEAR(0.5, qr.GetVal<double>("Quantity", 1), 0.00001);
}

TEST_F(StorageTest, UniformBuyingSize){
  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <throughput>1</throughput>"
    "   <buying_size_type>Uniform</buying_size_type>"
    "   <buying_size_min>0.5</buying_size_min>"
    "   <buying_size_max>0.7</buying_size_max>";

  int simdur = 2;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").Finalize();
  int id = sim.Run();

  cyclus::QueryResult qr = sim.db().Query("Resources", NULL);
  EXPECT_NEAR(0.56393, qr.GetVal<double>("Quantity", 0), 0.00001);
  EXPECT_NEAR(0.68825, qr.GetVal<double>("Quantity", 1), 0.00001);
}

TEST_F(StorageTest, NormalBuyingSize){
  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <throughput>1</throughput>"
    "   <buying_size_type>Normal</buying_size_type>"
    "   <buying_size_mean>0.5</buying_size_mean>"
    "   <buying_size_stddev>0.1</buying_size_stddev>";

  int simdur = 2;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").Finalize();

  int id = sim.Run();

  cyclus::QueryResult qr = sim.db().Query("Resources", NULL);
  EXPECT_NEAR(0.64083, qr.GetVal<double>("Quantity", 0), 0.00001);
  EXPECT_NEAR(0.32648, qr.GetVal<double>("Quantity", 1), 0.00001);
}

TEST_F(StorageTest, NormalActiveDormantBuyingSize){
    std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <throughput>1</throughput>"
    "   <active_buying_frequency_type>Normal</active_buying_frequency_type>"
    "   <active_buying_mean>3</active_buying_mean>"
    "   <active_buying_stddev>1</active_buying_stddev>"
    "   <dormant_buying_frequency_type>Normal</dormant_buying_frequency_type>"
    "   <dormant_buying_mean>2</dormant_buying_mean>"
    "   <dormant_buying_stddev>1</dormant_buying_stddev>"
    "   <buying_size_type>Normal</buying_size_type>"
    "   <buying_size_mean>0.5</buying_size_mean>"
    "   <buying_size_stddev>0.1</buying_size_stddev>";

  int simdur = 15;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").capacity(5).Finalize();
  sim.AddSink("dry_spent").Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("Commodity", "==", std::string("spent_fuel")));
  cyclus::QueryResult qr = sim.db().Query("Transactions", &conds);
  int n_trans = qr.rows.size();
  EXPECT_EQ(10, n_trans) << "expected 10 transactions, got " << n_trans;
  // confirm that transactions are only occurring during active periods
  // first cycle includes time steps 0 - 3
  EXPECT_EQ(0, qr.GetVal<int>("Time", 0));
  EXPECT_EQ(3, qr.GetVal<int>("Time", 3));
  // second cycle (rows 4 and 4) include time steps 6 and 7
  EXPECT_EQ(6, qr.GetVal<int>("Time", 4));
  EXPECT_EQ(7, qr.GetVal<int>("Time", 5));
  // third cycle (row 6) includes time step 8 -9
  EXPECT_EQ(8, qr.GetVal<int>("Time", 6));
  EXPECT_EQ(9, qr.GetVal<int>("Time", 7));
  // fourth cycle (rows  8, 9) includes time steps 13 - 14
  EXPECT_EQ(13, qr.GetVal<int>("Time", 8));
  EXPECT_EQ(14, qr.GetVal<int>("Time", 9));

  qr = sim.db().Query("Resources", NULL);
  EXPECT_NEAR(0.61256, qr.GetVal<double>("Quantity", 0), 0.00001);
  EXPECT_NEAR(0.62217, qr.GetVal<double>("Quantity", 1), 0.00001);
  EXPECT_NEAR(0.39705, qr.GetVal<double>("Quantity", 2), 0.00001);
}

TEST_F(StorageTest, IncorrectBuyPolSetupUniform) {
  // uniform missing min and max
  std::string config_uniform =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <throughput>1</throughput>"
    "   <active_buying_frequency_type>Uniform</active_buying_frequency_type>";

  int simdur = 15;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config_uniform,
                                         simdur);
  EXPECT_THROW(sim.Run(), cyclus::ValueError);
}

TEST_F(StorageTest, IncorrectBuyPolSetupNormal) {
  // normal missing mean and std dev
  std::string config_normal =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <throughput>1</throughput>"
    "   <active_buying_frequency_type>Normal</active_buying_frequency_type>";
  int simdur = 15;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config_normal,
                                         simdur);
  EXPECT_THROW(sim.Run(), cyclus::ValueError);
}

TEST_F(StorageTest, IncorrectBuyPolSetupMinMax) {
  // tries to set min > max
  std::string config_uniform_min_bigger_max =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <throughput>1</throughput>"
    "   <active_buying_frequency_type>Uniform</active_buying_frequency_type>"
    "   <active_buying_min>3</active_buying_min>"
    "   <active_buying_max>2</active_buying_max>";

  int simdur = 15;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), 
                                         config_uniform_min_bigger_max, simdur);
  EXPECT_THROW(sim.Run(), cyclus::ValueError);
}

TEST_F(StorageTest, PositionInitialize){
  // Verify Storage behavior

  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <residence_time>1</residence_time>"
    "   <max_inv_size>10</max_inv_size>";

  int simdur = 3;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").Finalize();
  sim.AddSink("dry_spent").Finalize();

  int id = sim.Run();

  cyclus::QueryResult qr = sim.db().Query("AgentPosition", NULL);
  EXPECT_EQ(qr.GetVal<double>("Latitude"), 0.0);
  EXPECT_EQ(qr.GetVal<double>("Longitude"), 0.0);
}

TEST_F(StorageTest, Longitude){
  // Verify Storage behavior

  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <residence_time>1</residence_time>"
    "   <max_inv_size>10</max_inv_size>"
    "   <latitude>50.0</latitude> "
    "   <longitude>35.0</longitude> ";

  int simdur = 3;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").Finalize();
  sim.AddSink("dry_spent").Finalize();

  int id = sim.Run();

  cyclus::QueryResult qr = sim.db().Query("AgentPosition", NULL);
  EXPECT_EQ(qr.GetVal<double>("Latitude"), 50.0);
  EXPECT_EQ(qr.GetVal<double>("Longitude"), 35.0);
}

TEST_F(StorageTest, RQ_Inventory_Invalid) {
  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <max_inv_size>5</max_inv_size>"
    "   <reorder_point>2</reorder_point>"
    "   <reorder_quantity>10</reorder_quantity>";

  int simdur = 2;
 
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Storage"), config, simdur);

  EXPECT_THROW(int id = sim.Run(), cyclus::ValueError);
}

TEST_F(StorageTest, RQ_Inventory) {
  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <max_inv_size>5</max_inv_size>"
    "   <reorder_point>2</reorder_point>"
    "   <reorder_quantity>3</reorder_quantity>";

  int simdur = 5;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").capacity(5).Finalize();
  sim.AddSink("dry_spent").Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("Commodity", "==", std::string("spent_fuel")));
  cyclus::QueryResult qr = sim.db().Query("Transactions", &conds);
  int n_trans = qr.rows.size();

  EXPECT_EQ(3, n_trans) << "expected 3 transactions, got " << n_trans;
  // check that the transactions occur at the expected time (0, 2, 4)
  EXPECT_EQ(0, qr.GetVal<int>("Time", 0));
  EXPECT_EQ(2, qr.GetVal<int>("Time", 1));
  EXPECT_EQ(4, qr.GetVal<int>("Time", 2));

  // check that all transactions are of size 3
  qr = sim.db().Query("Resources", NULL);
  EXPECT_EQ(3, qr.GetVal<double>("Quantity", 0));
}

TEST_F(StorageTest, sS_Inventory) {
  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <max_inv_size>5</max_inv_size>"
    "   <reorder_point>2</reorder_point>";

  int simdur = 5;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").capacity(5).Finalize();
  sim.AddSink("dry_spent").Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("Commodity", "==", std::string("spent_fuel")));
  cyclus::QueryResult qr = sim.db().Query("Transactions", &conds);
  int n_trans = qr.rows.size();
  EXPECT_EQ(3, n_trans) << "expected 3 transactions, got " << n_trans;
  // check that the transactions occur at the expected time (0, 2, 4)
  EXPECT_EQ(0, qr.GetVal<int>("Time", 0));
  EXPECT_EQ(2, qr.GetVal<int>("Time", 1));
  EXPECT_EQ(4, qr.GetVal<int>("Time", 2));

  // check that all transactions are of size 5
  qr = sim.db().Query("Resources", NULL);
  EXPECT_EQ(5, qr.GetVal<double>("Quantity", 0));
}

TEST_F(StorageTest, CCap_Inventory) {
  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <throughput>1</throughput> "
    "   <cumulative_cap>2</cumulative_cap> "
    "   <dormant_buying_frequency_type>Fixed</dormant_buying_frequency_type> "
    "   <dormant_buying_val>2</dormant_buying_val> ";

  int simdur = 9;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);

  sim.AddSource("spent_fuel").capacity(5).Finalize();
  sim.AddSink("dry_spent").Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> conds;
  conds.push_back(cyclus::Cond("Commodity", "==", std::string("spent_fuel")));
  cyclus::QueryResult qr = sim.db().Query("Transactions", &conds);
  int n_trans = qr.rows.size();
  EXPECT_EQ(5, n_trans) << "expected 5 transactions, got " << n_trans;
  // check that the transactions occur at the expected time (0, 1, 4, 5, 8)
  EXPECT_EQ(0, qr.GetVal<int>("Time", 0));
  EXPECT_EQ(1, qr.GetVal<int>("Time", 1));
  EXPECT_EQ(4, qr.GetVal<int>("Time", 2));
  EXPECT_EQ(5, qr.GetVal<int>("Time", 3));
  EXPECT_EQ(8, qr.GetVal<int>("Time", 4));

  // check that transactions are of size 1
  qr = sim.db().Query("Resources", NULL);
  EXPECT_EQ(1, qr.GetVal<double>("Quantity", 0));
  EXPECT_EQ(1, qr.GetVal<double>("Quantity", 4));
}

TEST_F(StorageTest, PackageExactly) {
  // resource can be packaged without splitting or merging
  std::string config =
    "   <in_commods> <val>spent_fuel</val> </in_commods> "
    "   <out_commods> <val>dry_spent</val> </out_commods> "
    "   <package>foo</package>";

  int simdur = 3;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);
  sim.context()->AddPackage("foo", 1, 2, "first");
  cyclus::Package::Ptr p = sim.context()->GetPackage("foo");

  sim.AddSource("spent_fuel").capacity(2).Finalize();
  sim.AddSink("dry_spent").Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> tr_conds;
  tr_conds.push_back(cyclus::Cond("Commodity", "==", std::string("dry_spent")));
  cyclus::QueryResult qr_trans = sim.db().Query("Transactions", &tr_conds);
  // two transactions out of storage, happening at time 1 and 2
  EXPECT_EQ(2, qr_trans.rows.size());

  EXPECT_EQ(1, qr_trans.GetVal<int>("Time", 0));
  EXPECT_EQ(2, qr_trans.GetVal<int>("Time", 1));

  std::vector<cyclus::Cond> res_conds;
  res_conds.push_back(cyclus::Cond("PackageName", "==", p->name()));
  cyclus::QueryResult qr_res = sim.db().Query("Resources", &res_conds);
  // two resources that have been packaged, each of size two
  EXPECT_EQ(qr_res.rows.size(), 2);
  EXPECT_EQ(qr_res.GetVal<double>("Quantity", 0), 2);
  EXPECT_EQ(qr_res.GetVal<double>("Quantity", 1), 2);
}

TEST_F(StorageTest, PackageSplitEqual) {
  // Resources must be split into two to package. Packaging strategy equal
  std::string config =
    "   <in_commods> <val>commodity</val> </in_commods> "
    "   <out_commods> <val>commodity1</val> </out_commods> "
    "   <package>foo</package>";

  int simdur = 3;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);
  sim.context()->AddPackage("foo", 1, 2, "equal");
  cyclus::Package::Ptr p = sim.context()->GetPackage("foo");

  sim.AddSource("commodity").capacity(3).Finalize();
  sim.AddSink("commodity1").Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> tr_conds;
  tr_conds.push_back(cyclus::Cond("Commodity", "==", std::string("commodity1")));
  cyclus::QueryResult qr_trans = sim.db().Query("Transactions", &tr_conds);
  // four transactions out of storage. Each resource is split, so two 
  // transactions at time 1, two at time 2
  EXPECT_EQ(4, qr_trans.rows.size());

  EXPECT_EQ(1, qr_trans.GetVal<int>("Time", 0));
  EXPECT_EQ(1, qr_trans.GetVal<int>("Time", 1));
  EXPECT_EQ(2, qr_trans.GetVal<int>("Time", 2));
  EXPECT_EQ(2, qr_trans.GetVal<int>("Time", 3));

  std::vector<cyclus::Cond> res_conds;
  res_conds.push_back(cyclus::Cond("PackageName", "==", p->name()));
  cyclus::QueryResult qr_res = sim.db().Query("Resources", &res_conds);
  // because package does split-equally, resources are all of size 1.5 (3/2)
  EXPECT_EQ(qr_res.rows.size(), 4);
  EXPECT_EQ(1.5, qr_res.GetVal<double>("Quantity", 0));
  EXPECT_EQ(1.5, qr_res.GetVal<double>("Quantity", 1));
  EXPECT_EQ(1.5, qr_res.GetVal<double>("Quantity", 2));
  EXPECT_EQ(1.5, qr_res.GetVal<double>("Quantity", 3));
}

TEST_F(StorageTest, PackageSplitFirst) {
  // Resources must be split into two to package. Packaging strategy first
  std::string config =
    "   <in_commods> <val>commodity</val> </in_commods> "
    "   <out_commods> <val>commodity1</val> </out_commods> "
    "   <package>foo</package>";

  int simdur = 3;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);
  sim.context()->AddPackage("foo", 1, 2, "first");
  cyclus::Package::Ptr p = sim.context()->GetPackage("foo");

  sim.AddSource("commodity").capacity(3).Finalize();
  sim.AddSink("commodity1").Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> tr_conds;
  tr_conds.push_back(cyclus::Cond("Commodity", "==", std::string("commodity1")));
  cyclus::QueryResult qr_trans = sim.db().Query("Transactions", &tr_conds);
  // four transactions out of storage. Each resource is split, so two 
  // transactions at time 1, two at time 2
  EXPECT_EQ(4, qr_trans.rows.size());

  EXPECT_EQ(1, qr_trans.GetVal<int>("Time", 0));
  EXPECT_EQ(1, qr_trans.GetVal<int>("Time", 1));
  EXPECT_EQ(2, qr_trans.GetVal<int>("Time", 2));
  EXPECT_EQ(2, qr_trans.GetVal<int>("Time", 3));

  std::vector<cyclus::Cond> res_conds;
  res_conds.push_back(cyclus::Cond("PackageName", "==", p->name()));
  cyclus::QueryResult qr_res = sim.db().Query("Resources", &res_conds);
  // because package does split-first, resources are size 2 and 1
  EXPECT_EQ(qr_res.rows.size(), 4);

  // order of trade execution is not guaranteed. Therefore, create vector, 
  // sort by size, and then check values
  std::vector<double> pkgd_t0 = {qr_res.GetVal<double>("Quantity", 0),
                                    qr_res.GetVal<double>("Quantity", 1)};
  std::sort(pkgd_t0.begin(), pkgd_t0.end(), std::greater<double>());
  std::vector<double> exp_t0 = {2, 1};

  EXPECT_EQ(exp_t0, pkgd_t0);

  std::vector<double> pkgd_t1 = {qr_res.GetVal<double>("Quantity", 2),
                                    qr_res.GetVal<double>("Quantity", 3)};
  std::sort(pkgd_t1.begin(), pkgd_t1.end(), std::greater<double>());
  std::vector<double> exp_t1 = {2, 1};

  EXPECT_EQ(exp_t1, pkgd_t1);
}

TEST_F(StorageTest, PackageMerge) {
  std::string config =
    "   <in_commods> <val>commodity</val> </in_commods> "
    "   <out_commods> <val>commodity1</val> </out_commods> "
    "   <throughput>1</throughput> "
    "   <package>foo</package>";

  int simdur = 5;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);
  sim.context()->AddPackage("foo", 1, 2, "first");
  cyclus::Package::Ptr p = sim.context()->GetPackage("foo");

  sim.AddSource("commodity").capacity(0.5).Finalize();
  sim.AddSink("commodity1").Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> tr_conds;
  tr_conds.push_back(cyclus::Cond("Commodity", "==", std::string("commodity1")));

  cyclus::QueryResult qr_trans = sim.db().Query("Transactions", &tr_conds);
  // two transactions out of storage. Because the source only provides 0.5 each
  // time step, it takes two time steps to acquire enough material to package.
  // Therefore transactions at time 2 and 4
  EXPECT_EQ(2, qr_trans.rows.size());

  EXPECT_EQ(2, qr_trans.GetVal<int>("Time", 0));
  EXPECT_EQ(4, qr_trans.GetVal<int>("Time", 1));

  std::vector<cyclus::Cond> res_conds;
  res_conds.push_back(cyclus::Cond("PackageName", "==", p->name()));
  cyclus::QueryResult qr_res = sim.db().Query("Resources", &res_conds);
  // Combines two 0.5 mass resources to make packages with mass 1
  EXPECT_EQ(2, qr_res.rows.size());
  EXPECT_EQ(1, qr_res.GetVal<double>("Quantity", 0));
  EXPECT_EQ(1, qr_res.GetVal<double>("Quantity", 1));
}

TEST_F(StorageTest, TransportUnit) {
    std::string config =
    "   <in_commods> <val>commodity</val> </in_commods> "
    "   <out_commods> <val>commodity1</val> </out_commods> "
    "   <throughput>3</throughput> "
    "   <package>foo</package>"
    "   <transport_unit>bar</transport_unit>";

  int simdur = 3;

  cyclus::MockSim sim(cyclus::AgentSpec (":cycamore:Storage"), config, simdur);
  sim.context()->AddPackage("foo", 1, 1, "first");
  cyclus::Package::Ptr p = sim.context()->GetPackage("foo");
  sim.context()->AddTransportUnit("bar", 2, 2, "first");

  sim.AddSource("commodity").Finalize();
  sim.AddSink("commodity1").Finalize();

  int id = sim.Run();

  std::vector<cyclus::Cond> tr_conds;
  tr_conds.push_back(cyclus::Cond("Commodity", "==", std::string("commodity1")));

  cyclus::QueryResult qr_trans = sim.db().Query("Transactions", &tr_conds);
  // 6 transactions. While all three units could be packaged in one time step,
  // the transport unit only allows two packages to be transported. Therefore,
  // zero transactions the first timestep (material coming to storage from
  // source). Then only two packages can be shipped at time step 1. Then the
  // two packages plus the leftover material is able to ship four packages,
  // two transport units in time 2
  EXPECT_EQ(6, qr_trans.rows.size());

  EXPECT_EQ(1, qr_trans.GetVal<int>("Time", 0));
  EXPECT_EQ(1, qr_trans.GetVal<int>("Time", 1));
  EXPECT_EQ(2, qr_trans.GetVal<int>("Time", 2));
  EXPECT_EQ(2, qr_trans.GetVal<int>("Time", 3));
  EXPECT_EQ(2, qr_trans.GetVal<int>("Time", 4));
  EXPECT_EQ(2, qr_trans.GetVal<int>("Time", 5));

  std::vector<cyclus::Cond> res_conds;
  res_conds.push_back(cyclus::Cond("PackageName", "==", p->name()));
  cyclus::QueryResult qr_res = sim.db().Query("Resources", &res_conds);
  // All pkgd resources are size 1
  EXPECT_EQ(6, qr_res.rows.size());

  EXPECT_EQ(1, qr_res.GetVal<double>("Quantity", 0));
  EXPECT_EQ(1, qr_res.GetVal<double>("Quantity", 5));
}

TEST_F(StorageTest, TimeSeriesTests) {
  const std::string input_commodity = "spent_fuel";
  const std::string output_commodity = "dry_spent";
  const int residence_time = 1;
  const double storage_throughput = 4;
  const double inventory_capacity = 10;
  const double source_throughput = 3;
  const double sink_throughput = 2;
  std::stringstream config;
  config << "   <in_commods> <val>" << input_commodity
         << "</val> </in_commods> "
         << "   <out_commods> <val>" << output_commodity
         << "</val> </out_commods> "
         << "   <residence_time>" << residence_time << "</residence_time>"
         << "   <throughput>" << storage_throughput << "</throughput>"
         << "   <max_inv_size>" << inventory_capacity << "</max_inv_size>";

  int simdur = 4;
  cyclus::MockSim sim(cyclus::AgentSpec(":cycamore:Storage"),
                      config.str(), simdur);
  // Three kilograms arrive each step, wait one step, and then enter stocks.
  // The sink removes 2 kg per step once stocks become available.
  sim.AddSource(input_commodity).capacity(source_throughput).Finalize();
  sim.AddSink(output_commodity).capacity(sink_throughput).Finalize();
  int id = sim.Run();

  cyclus::QueryResult qr =
      sim.db().Query("TimeSeriesdemand" + input_commodity, NULL);
  ASSERT_EQ(simdur, qr.rows.size());
  // Remaining capacity reflects material distributed across the input,
  // processing, ready, and stock buffers after each step.
  const double exp_remaining_capacity[] = {7, 4, 3, 2};
  for (int i = 0; i < simdur; ++i) {
    EXPECT_DOUBLE_EQ(exp_remaining_capacity[i], qr.GetVal<double>("Value", i));
  }

  qr = sim.db().Query("TimeSeriessupply" + output_commodity, NULL);
  ASSERT_EQ(simdur, qr.rows.size());
  // No stock is available initially because material waits one time step;
  // subsequent values are stock inventory after processing and sink trades.
  const double exp_stock_inventory[] = {0, 3, 4, 5};
  for (int i = 0; i < simdur; ++i) {
    EXPECT_DOUBLE_EQ(exp_stock_inventory[i], qr.GetVal<double>("Value", i));
  }
}

} // namespace cycamore

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
cyclus::Agent* StorageConstructor(cyclus::Context* ctx) {
  return new cycamore::Storage(ctx);
}

// required to get functionality in cyclus agent unit tests library
#ifndef CYCLUS_AGENT_TESTS_CONNECTED
int ConnectAgentTests();
static int cyclus_agent_tests_connected = ConnectAgentTests();
#define CYCLUS_AGENT_TESTS_CONNECTED cyclus_agent_tests_connected
#endif // CYCLUS_AGENT_TESTS_CONNECTED

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
INSTANTIATE_TEST_SUITE_P(StorageFac, FacilityTests,
                        ::testing::Values(&StorageConstructor));

INSTANTIATE_TEST_SUITE_P(StorageFac, AgentTests,
                        ::testing::Values(&StorageConstructor));
