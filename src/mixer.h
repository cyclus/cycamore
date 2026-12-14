#ifndef CYCAMORE_SRC_MIXER_H_
#define CYCAMORE_SRC_MIXER_H_

#include <string>
#include "cycamore_version.h"
#include "cyclus.h"

#pragma cyclus exec from cyclus.system import CY_LARGE_DOUBLE, CY_LARGE_INT, CY_NEAR_ZERO

namespace cycamore {

/// Mixer mixes N streams with fixed, static, user-specified
/// ratios into a single output stream. The Mixer has N input inventories:
/// one for each streams to be mixed, and one output stream. The supplying of
/// mixed material is constrained by available inventory of mixed material
/// quantities.
class Mixer
  : public cyclus::Facility {
#pragma cyclus note {   	  \
    "niche": "mixing facility",				  \
    "doc": "Mixer mixes N streams with fixed, static, user-specified" \
           " ratios into a single output stream. The Mixer has N input"\
           " inventories: one for each streams to be mixed, and one output"\
           " stream. The supplying of mixed material is constrained by "\
           " available inventory of mixed material quantities.", \
    }

  friend class MixerTest;

 public:
  Mixer(cyclus::Context* ctx);
  virtual ~Mixer(){};

  virtual void Tick();
  virtual void Tock(){};
  virtual void EnterNotify();

  virtual void AcceptMatlTrades(
      const std::vector<std::pair<cyclus::Trade<cyclus::Material>,
                                  cyclus::Material::Ptr> >& responses);

  virtual std::set<cyclus::RequestPortfolio<cyclus::Material>::Ptr>
  GetMatlRequests();

#pragma cyclus clone
#pragma cyclus initfromcopy
#pragma cyclus infiletodb
#pragma cyclus initfromdb
#pragma cyclus schema
#pragma cyclus annotations
#pragma cyclus snapshot
  // the following pragmas are ommitted and the functions are written
  // manually in order to handle the vector of resource buffers:
  //
  //     #pragma cyclus snapshotinv
  //     #pragma cyclus initinv

  virtual cyclus::Inventories SnapshotInv();
  virtual void InitInv(cyclus::Inventories& inv);

 protected:
#pragma cyclus var { \
    "alias": ["in_streams", [ "stream", [ "info", "mixing_ratio", "buf_size"], [ "commodities", "commodity", "unit_cost_mod"]]], \
    "uitype": ["oneormore", [ "pair", ["pair", "double", "double"], ["oneormore", "incommodity", "double"]]], \
    "uilabel": "Input Streams", \
    "doc": "Each stream has its own buffer and a finite, positive mixing " \
           "ratio. Use equal positive ratios for equal shares. Any listed " \
           "commodity can supply that stream, and they share its buffer " \
           "capacity. Each commodity's unit_cost_mod is added to the " \
           "supplier's unit cost for trade selection. Use zero for no " \
           "adjustment.", \
  }
  std::vector<std::pair<std::pair<double, double>, std::map<std::string, double> > > streams_;

#pragma cyclus var { \
    "default": [], \
    "uitype": ["oneormore", "inrecipe"], \
    "uilabel": "Input Stream Recipes", \
    "doc": "Optional recipe names in input stream order, one per stream. " \
           "Omit the list to request any composition on all streams, or use " \
           "an empty <val/> for a stream with no target composition.", \
    "infiletodb": {"read": "  ReadInputRecipes(sub);\n"}, \
  }
  std::vector<std::string> in_recipes;

  std::vector<std::map<std::string, double> > in_commods;
  std::vector<double> in_buf_sizes;
  std::vector<double> mixing_ratios;

  // custom SnapshotInv and InitInv and EnterNotify are used to persist this
  // state var.
  std::map<std::string, cyclus::toolkit::ResBuf<cyclus::Material> > streambufs;


#pragma cyclus var {                                                 \
  "doc" : "Commodity on which to offer/supply mixed fuel material.", \
  "uilabel" : "Output Commodity", "uitype" : "outcommodity", }
  std::string out_commod;

#pragma cyclus var { \
    "default": 1.0, \
    "uilabel": "Mixing Cost Per Unit", \
    "doc": "Operating cost per kg of mixed material, added to the " \
           "mass-weighted carried value of the output when bidding. " \
           "Must be finite and non-negative.", \
    "units": "Unit of Currency/kg", \
    "uitype": "range", \
    "range": [0.0, CY_LARGE_DOUBLE], \
  }
  double unit_cost;

#pragma cyclus var { \
    "doc" : "Maximum amount of mixed material that can be stored." \
            " If full, the facility halts operation until space becomes" \
            " available. Mixed batches are combined in this buffer.", \
    "uilabel": "Maximum Leftover Inventory", \
    "default": CY_LARGE_DOUBLE, \
    "uitype": "range", \
    "range": [0.0, CY_LARGE_DOUBLE], \
    "units": "kg", \
  }
  double out_buf_size;

#pragma cyclus var { "capacity" : "out_buf_size", }
  cyclus::toolkit::ResBuf<cyclus::Material> output;

#pragma cyclus var { \
    "default": CY_LARGE_DOUBLE, \
    "doc": "Maximum number of kg of fuel material that can be mixed per time step.", \
    "uilabel": "Maximum Throughput", \
    "uitype": "range", \
    "range": [0.0, CY_LARGE_DOUBLE], \
    "units": "kg", \
  }
  double throughput;

  // intra-time-step state - no need to be a state var
  // map<request, inventory name>
  std::map<cyclus::Request<cyclus::Material>*, std::string> req_inventories_;

  //// A policy for sending material
  cyclus::toolkit::MatlSellPolicy sell_policy;

  private:
  void ReadInputRecipes(cyclus::InfileTree* tree);
  std::vector<cyclus::Composition::Ptr> stream_recipes_;

  // Code Injection:
  #include "toolkit/position.cycpp.h"
  
};

}  // namespace cycamore

#endif  // CYCAMORE_SRC_MIXER_H_
