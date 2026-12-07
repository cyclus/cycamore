#ifndef CYCAMORE_SRC_FUNCTIONAL_SOURCE_H_
#define CYCAMORE_SRC_FUNCTIONAL_SOURCE_H_

#include <set>
#include <vector>

#include "cyclus.h"
#include "cycamore_version.h"
#include "toolkit/symbolic_functions.h"

#pragma cyclus exec from cyclus.system import CY_LARGE_DOUBLE, CY_LARGE_INT, CY_NEAR_ZERO

namespace cycamore {

class Context;

/// This facility acts as a source of material with a throughput (per time step)
/// capacity defined by a function and a lifetime capacity defined by a total inventory
/// size.  It offers its material as a single commodity. If a composition
/// recipe is specified, it provides that single material composition to
/// requesters.  If unspecified, the source provides materials with the exact
/// requested compositions.  The inventory size defaults to
/// infinite.  Supplies material results in corresponding decrease in
/// inventory, and when the inventory size reaches zero, the source can provide
/// no more material.
class FunctionalSource : public cyclus::Facility {
  friend class FunctionalSourceTest;
 public:

  FunctionalSource(cyclus::Context* ctx);

  virtual ~FunctionalSource();

  virtual std::string version() { return CYCAMORE_VERSION; }

  #pragma cyclus note { \
    "doc": "This facility acts as a source of material with a throughput (per time step)\n" \
           "capacity defined by a function and a lifetime capacity defined by a total inventory\n" \
           "size.  It offers its material as a single commodity. If a composition\n" \
           "recipe is specified, it provides that single material composition to\n" \
           "requesters.  If unspecified, the source provides materials with the exact\n" \
           "requested compositions.  The inventory size defaults to\n" \
           "infinite.  Supplies material results in corresponding decrease in\n" \
           "inventory, and when the inventory size reaches zero, the source can provide\n" \
           "no more material.\n" \
           "", \
  }

  #pragma cyclus def clone
  #pragma cyclus def schema
  #pragma cyclus def annotations
  #pragma cyclus def infiletodb
  #pragma cyclus def snapshot
  #pragma cyclus def snapshotinv
  #pragma cyclus def initinv

  virtual void InitFrom(FunctionalSource* m);

  virtual void InitFrom(cyclus::QueryableBackend* b);

  virtual void Tick();

  virtual void Tock() {};

  virtual void CreateInventory(double qty);

  virtual std::string str();

  virtual std::set<cyclus::BidPortfolio<cyclus::Material>::Ptr>
      GetMatlBids(cyclus::CommodMap<cyclus::Material>::type&
                  commod_requests);

  virtual void EnterNotify();

  /// --- Facility Members ---
  /// perform module-specific tasks when entering the simulation
  virtual void Build(cyclus::Agent* parent);

  virtual void GetMatlTrades(
    const std::vector< cyclus::Trade<cyclus::Material> >& trades,
    std::vector<std::pair<cyclus::Trade<cyclus::Material>,
    cyclus::Material::Ptr> >& responses);

 private:
 // Code Injection:
 #include "toolkit/position.cycpp.h"

  #pragma cyclus var { \
    "tooltip": "source output commodity", \
    "doc": "Output commodity on which the source offers material.", \
    "uilabel": "Output Commodity", \
    "uitype": "outcommodity", \
  }
  std::string outcommod;

  #pragma cyclus var { \
    "tooltip": "name of material recipe to provide", \
    "doc": "Name of composition recipe that this source provides regardless " \
           "of requested composition. If empty, source creates and provides " \
           "whatever compositions are requested.", \
    "uilabel": "Output Recipe", \
    "default": "", \
    "uitype": "outrecipe", \
  }
  std::string outrecipe;

  #pragma cyclus var { \
    "doc": "Total amount of material this source has remaining." \
           " Every trade decreases this value by the supplied material " \
           "quantity.  When it reaches zero, the source cannot provide any " \
           " more material.", \
    "default": CY_LARGE_DOUBLE, \
    "uitype": "range", \
    "range": [0.0, CY_LARGE_DOUBLE], \
    "uilabel": "Initial Inventory", \
    "units": "kg", \
  }
  double inventory_size;

  #pragma cyclus var { \
    "tooltip": "type of symbolic function for throughput per time step", \
    "doc": "Symbolic function used to calculate variable throughput." \
           "Function options include 'linear' and 'exponential'.", \
    "uilabel": "Throughput Function Type", \
  }
  std::string throughput_function;

  #pragma cyclus var { \
    "default": [], \
    "tooltip": "parameters for symbolic function representing throughput", \
    "doc": "Parameters for variable throughput symbolic function in order." \
           "The 'linear' takes [a, b] for a function with the form " \
           "f(t) = a*t + b, where t is time. The 'exponential' takes " \
           "[a, b, c] for a function with the form f(t) = a*exp(b*t) + c.", \
    "uilabel": "Throughout Function Parameters", \
    "uitype": "symbolicfunctionparams", \
  }
  std::vector<double> throughput_params;

  #pragma cyclus var { \
    "default": "unpackaged", \
    "tooltip": "name of package to provide material in", \
    "doc": "Name of package that this source provides. Offers will only be" \
           "made in packagable quantities of material.", \
    "uilabel": "Output Package Type", \
    "uitype": "package", \
  }
  std::string package;

  #pragma cyclus var { \
    "default": "unrestricted", \
    "tooltip": "name of transport unit to ship packages in", \
    "doc": "Name of transport unit that this source uses to ship packages of " \
           "material. Offers will only be made in shippable quantities of " \
           "packages. Optional if packaging is used, but use of transport " \
           "units requires packaging type to also be set", \
    "uilabel": "Output Transport Unit Type", \
    "uitype": "transportunit", \
  }
  std::string transport_unit;

  #pragma cyclus var { \
    "default": 0, \
    "doc": "Setting incremental_production to true will force the Source to call " \
           "Material::Create every time step to create the material it " \
           "produces up to its throughput incrementally instead of " \
           "in a single batch when the facility is built.", \
    "tooltip": "Produce material incrementally", \
    "uilabel": "Incremental Production", \
    "uitype": "bool", \
  }
  bool incremental_production;

  #pragma cyclus var { \
    "tooltip":"Material buffer"}
  cyclus::toolkit::ResBuf<cyclus::Material> inventory;

  double throughput;

  cyclus::toolkit::SymFunction::Ptr variable_throughput;

  void SetPackage();

  void CalculateThroughput();
};

}  // namespace cycamore

#endif  // CYCAMORE_SRC_FUNCTIONAL_SOURCE_H_
