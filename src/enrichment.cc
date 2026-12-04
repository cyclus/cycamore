// Implements the Enrichment class
#include "enrichment.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <sstream>
#include <vector>

#include <boost/lexical_cast.hpp>

using cyclus::Material;

namespace cycamore {

namespace {
constexpr cyclus::Nuc kU235 = 922350000;
constexpr cyclus::Nuc kU238 = 922380000;
}  // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Enrichment::Enrichment(cyclus::Context* ctx)
    : cyclus::Facility(ctx),
      tails_assay(0),
      swu_capacity(0),
      max_enrich(1),
      initial_feed(0),
      feed_commod(""),
      feed_recipe(""),
      product_commod(""),
      tails_commod(""),
      unit_cost(cyclus::kDefaultUnitCost),
      unit_cost_mod(cyclus::kDefaultUnitCostMod),
      order_prefs(true),
      inventory(true) {}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Enrichment::~Enrichment() {}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
std::string Enrichment::str() {
  Material::Ptr feed = inventory.empty() ? Material::Ptr() : inventory.Peek();
  double feed_assay = feed ? cyclus::toolkit::UraniumAssayMass(feed) : 0.0;
  std::stringstream ss;
  ss << cyclus::Facility::str() << " with enrichment facility parameters:"
     << " * SWU capacity: " << SwuCapacity()
     << " * Tails assay: " << tails_assay << " * Feed assay: " << feed_assay
     << " * Unit cost per SWU: " << unit_cost
     << " * Input cyclus::Commodity: " << feed_commod
     << " * Output cyclus::Commodity: " << product_commod
     << " * Tails cyclus::Commodity: " << tails_commod;
  return ss.str();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Enrichment::Build(cyclus::Agent* parent) {
  Facility::Build(parent);

  if (initial_feed > 0) {
    inventory.Push(Material::Create(this, initial_feed,
                                    context()->GetRecipe(feed_recipe)));
    }
  if (initial_tails > 0) {
      cyclus::CompMap comp;
      comp[kU235] = tails_assay;
      comp[kU238] = 1 - tails_assay;
      tails.Push(Material::Create(
          this, initial_tails, cyclus::Composition::CreateFromMass(comp)));
    }

  LOG(cyclus::LEV_DEBUG2, "EnrFac") << "Enrichment "
                                    << " entering the simuluation: ";
  LOG(cyclus::LEV_DEBUG2, "EnrFac") << str();
}

void Enrichment::EnterNotify() {
  cyclus::Facility::EnterNotify();
  InitializePosition();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Enrichment::Tick() {
  current_swu_capacity = SwuCapacity();

}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Enrichment::Tock() {
  using cyclus::toolkit::RecordTimeSeries;
  LOG(cyclus::LEV_INFO4, "EnrFac") << prototype() << " used "
                                   << intra_timestep_swu_ << " SWU";
  RecordTimeSeries<cyclus::toolkit::ENRICH_SWU>(this, intra_timestep_swu_);
  LOG(cyclus::LEV_INFO4, "EnrFac") << prototype() << " used "
                                   << intra_timestep_feed_ << " feed";
  RecordTimeSeries<cyclus::toolkit::ENRICH_FEED>(this, intra_timestep_feed_);
  RecordTimeSeries<double>("demand"+feed_commod, this, intra_timestep_feed_);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
std::set<cyclus::RequestPortfolio<Material>::Ptr>
Enrichment::GetMatlRequests() {
  using cyclus::RequestPortfolio;

  std::set<RequestPortfolio<Material>::Ptr> ports;
  RequestPortfolio<Material>::Ptr port(new RequestPortfolio<Material>());
  Material::Ptr mat = Request_();
  double amt = mat->quantity();

  if (amt > cyclus::eps_rsrc()) {
    port->AddRequest(mat, this, feed_commod, unit_cost_mod);
    ports.insert(port);
  }

  return ports;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Enrichment::AdjustMatlParams(
    cyclus::RequestBidMap<Material>::type& rb_map) {
  if (!order_prefs) {
    return;
  }

  for (auto& request : rb_map) {
    auto& bids = request.second;
    for (auto bid = bids.begin(); bid != bids.end();) {
      cyclus::toolkit::MatQuery offer(bid->first->offer());
      double u235_fraction = offer.mass_frac(kU235);
      if (u235_fraction == 0.0) {
        bid = bids.erase(bid);
      } else {
        // Apply a discount of one currency unit per kg per unit of mass
        // fraction, retaining the supplier cost and request modifier.
        bid->second -= u235_fraction;
        ++bid;
      }
    }
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Enrichment::AcceptMatlTrades(
    const std::vector<std::pair<cyclus::Trade<Material>,
                                Material::Ptr> >& responses) {
  // see
  // http://stackoverflow.com/questions/5181183/boostshared-ptr-and-inheritance
  std::vector<std::pair<cyclus::Trade<Material>,
                        Material::Ptr> >::const_iterator it;
  for (it = responses.begin(); it != responses.end(); ++it) {
    AddMat_(it->second);
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
std::set<cyclus::BidPortfolio<Material>::Ptr> Enrichment::GetMatlBids(
    cyclus::CommodMap<Material>::type& out_requests) {
  using cyclus::BidPortfolio;
  using cyclus::CapacityConstraint;
  using cyclus::Converter;
  using cyclus::Request;
  using cyclus::toolkit::MatVec;
  using cyclus::toolkit::RecordTimeSeries;

  std::set<BidPortfolio<Material>::Ptr> ports;

  RecordTimeSeries<double>("supply" + tails_commod, this, tails.quantity());
  RecordTimeSeries<double>("supply" + product_commod, this, inventory.quantity());
  if (out_requests.count(tails_commod) > 0 && !tails.empty()) {
    MatVec lots = tails.PopN(tails.count());
    tails.Push(lots);
    // Each lot has its own limit because its composition is quoted separately.
    for (const Material::Ptr& lot : lots) {
      if (lot->quantity() <= cyclus::eps_rsrc()) {
        continue;
      }
      BidPortfolio<Material>::Ptr port(new BidPortfolio<Material>());
      for (Request<Material>* req : out_requests.at(tails_commod)) {
        port->AddBid(req, lot, this, false, 0.0);
      }
      port->AddConstraint(CapacityConstraint<Material>(lot->quantity()));
      ports.insert(port);
    }
  }

  // A zero SWU budget idles production while still allowing tails trades.
  if (out_requests.count(product_commod) > 0 && inventory.quantity() > 0 &&
      swu_capacity > 0.0) {
    BidPortfolio<Material>::Ptr commod_port(new BidPortfolio<Material>());
    Material::Ptr feed = inventory.Peek();
    double feed_assay = cyclus::toolkit::UraniumAssayMass(feed);
    double feed_uranium_fraction =
        cyclus::toolkit::UraniumQty(feed) / feed->quantity();
    Converter<Material>::Ptr swu_converter(
        new SWUConverter(feed_assay, tails_assay));
    Converter<Material>::Ptr feed_converter(
        new NatUConverter(feed_assay, tails_assay, feed_uranium_fraction));

    std::vector<Request<Material>*>& commod_requests =
        out_requests[product_commod];
    std::vector<Request<Material>*>::iterator it;
    for (it = commod_requests.begin(); it != commod_requests.end(); ++it) {
      Request<Material>* req = *it;
      Material::Ptr mat = req->target();
      double request_enrich = cyclus::toolkit::UraniumAssayMass(mat);
      if (mat->quantity() > 0.0 && ValidReq(mat) &&
          ((request_enrich < max_enrich) ||
           (cyclus::AlmostEq(request_enrich, max_enrich)))) {
        Material::Ptr offer = Offer_(mat);
        double feed_cost = feed_converter->convert(offer) * feed->unit_value();
        double swu_cost = swu_converter->convert(offer) * unit_cost;
        double bid_cost = (feed_cost + swu_cost) / offer->quantity();
        commod_port->AddBid(req, offer, this, false, bid_cost);
      }
    }

    CapacityConstraint<Material> swu(swu_capacity, swu_converter);
    CapacityConstraint<Material> natu(inventory.quantity(), feed_converter);
    commod_port->AddConstraint(swu);
    commod_port->AddConstraint(natu);

    LOG(cyclus::LEV_INFO5, "EnrFac")
        << prototype() << " adding a swu constraint of " << swu.capacity();
    LOG(cyclus::LEV_INFO5, "EnrFac")
        << prototype() << " adding a natu constraint of " << natu.capacity();
    ports.insert(commod_port);
  }
  return ports;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Enrichment::ValidReq(const Material::Ptr mat) {
  cyclus::toolkit::MatQuery q(mat);
  return q.mass_frac(kU238) > 0.0 &&
         cyclus::toolkit::UraniumAssayMass(mat) > tails_assay;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Enrichment::GetMatlTrades(
    const std::vector<cyclus::Trade<Material> >& trades,
    std::vector<std::pair<cyclus::Trade<Material>,
                          Material::Ptr> >& responses) {
  using cyclus::toolkit::Assays;
  using cyclus::toolkit::MatVec;
  using cyclus::toolkit::UraniumAssayMass;

  intra_timestep_swu_ = 0;
  intra_timestep_feed_ = 0;

  // Check the combined awards before extracting any material from the buffers.
  const bool has_feed = !inventory.empty();
  Material::Ptr feed = has_feed ? inventory.Peek() : Material::Ptr();
  const double feed_assay = feed ? UraniumAssayMass(feed) : 0.0;
  const double feed_fraction =
      feed ? cyclus::toolkit::UraniumQty(feed) / feed->quantity() : 0.0;
  NatUConverter feed_converter(feed_assay, tails_assay, feed_fraction);
  double swu_used = 0.0;
  double feed_used = 0.0;
  std::map<Material::Ptr, double> tails_used;
  for (const auto& trade : trades) {
    Material::Ptr offer = trade.bid->offer();
    if (trade.request->commodity() == tails_commod) {
      tails_used[offer] += trade.amt;
    } else {
      if (!has_feed) {
        throw cyclus::ValueError(Agent::InformErrorMsg("has no feed inventory."));
      }
      double product_assay = UraniumAssayMass(offer);
      Assays assays(feed_assay, product_assay, tails_assay);
      swu_used += cyclus::toolkit::SwuRequired(trade.amt, assays);
      feed_used += feed_converter.RequiredFeed(trade.amt, product_assay);
    }
  }
  if (cyclus::IsNegative(current_swu_capacity - swu_used)) {
    throw cyclus::ValueError(Agent::InformErrorMsg(
        "is being asked to provide more than its SWU capacity."));
  }
  if (feed_used > inventory.quantity() + cyclus::eps_rsrc()) {
    throw cyclus::ValueError(Agent::InformErrorMsg(
        "is being asked to consume more than its feed inventory."));
  }

  MatVec lots;
  if (!tails_used.empty()) {
    // ExtractQty changes the lot's mass, so detach the lots from ResBuf first.
    lots = tails.PopN(tails.count());
    std::size_t valid_lots = 0;
    for (const Material::Ptr& lot : lots) {
      auto used = tails_used.find(lot);
      if (used != tails_used.end() &&
          used->second <= lot->quantity() + cyclus::eps_rsrc()) {
        ++valid_lots;
      }
    }
    if (valid_lots != tails_used.size()) {
      tails.Push(lots);
      throw cyclus::ValueError(Agent::InformErrorMsg(
          "received a tails award for an unavailable lot or quantity."));
    }
  }

  auto restore_tails = [&]() {
    if (lots.empty()) {
      return;
    }
    // Keep existing remainders ahead of any tails generated by this exchange.
    MatVec new_tails = tails.PopN(tails.count());
    for (const Material::Ptr& lot : lots) {
      if (lot->quantity() > 0.0) {
        tails.Push(lot);
      }
    }
    tails.Push(new_tails);
  };
  try {
    for (const auto& trade : trades) {
      Material::Ptr offer = trade.bid->offer();
      Material::Ptr response;
      if (trade.request->commodity() == tails_commod) {
        response = offer->ExtractQty(std::min(trade.amt, offer->quantity()));
      } else {
        response = Enrich_(offer, trade.amt);
      }
      responses.push_back(std::make_pair(trade, response));
    }
  } catch (...) {
    restore_tails();
    throw;
  }
  restore_tails();
}
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Enrichment::AddMat_(Material::Ptr mat) {
  // Elements and isotopes other than U-235, U-238 are sent directly to tails
  cyclus::CompMap cm = mat->comp()->atom();
  bool extra_u = false;
  bool other_elem = false;
  for (cyclus::CompMap::const_iterator it = cm.begin(); it != cm.end(); ++it) {
    if (pyne::nucname::znum(it->first) == 92) {
      if (pyne::nucname::anum(it->first) != 235 &&
          pyne::nucname::anum(it->first) != 238 && it->second > 0) {
        extra_u = true;
      }
    } else if (it->second > 0) {
      other_elem = true;
    }
  }
  if (extra_u) {
    cyclus::Warn<cyclus::VALUE_WARNING>(
        "More than 2 isotopes of U.  "
        "Istopes other than U-235, U-238 are sent directly to tails.");
  }
  if (other_elem) {
    cyclus::Warn<cyclus::VALUE_WARNING>(
        "Non-uranium elements are "
        "sent directly to tails.");
  }

  LOG(cyclus::LEV_INFO5, "EnrFac") << prototype() << " is initially holding "
                                   << inventory.quantity() << " total.";

  try {
    inventory.Push(mat);
  } catch (cyclus::Error& e) {
    e.msg(Agent::InformErrorMsg(e.msg()));
    throw e;
  }

  LOG(cyclus::LEV_INFO5, "EnrFac")
      << prototype() << " added " << mat->quantity() << " of " << feed_commod
      << " to its inventory, which is holding " << inventory.quantity()
      << " total.";
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Material::Ptr Enrichment::Request_() {
  double qty = std::max(0.0, inventory.capacity() - inventory.quantity());
  return Material::CreateUntracked(qty,
                                           context()->GetRecipe(feed_recipe));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Material::Ptr Enrichment::Offer_(Material::Ptr mat) {
  cyclus::toolkit::MatQuery q(mat);
  cyclus::CompMap comp;
  comp[kU235] = q.atom_frac(kU235);
  comp[kU238] = q.atom_frac(kU238);
  return Material::CreateUntracked(
      mat->quantity(), cyclus::Composition::CreateFromAtom(comp));
}
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Material::Ptr Enrichment::Enrich_(Material::Ptr mat,
                                          double qty) {
  using cyclus::toolkit::Assays;
  using cyclus::toolkit::UraniumAssayMass;
  using cyclus::toolkit::SwuRequired;
  using cyclus::toolkit::TailsQty;

  if (inventory.empty()) {
    throw cyclus::ValueError(Agent::InformErrorMsg("has no feed inventory."));
  }
  Material::Ptr feed = inventory.Peek();
  double feed_assay = UraniumAssayMass(feed);
  double product_assay = UraniumAssayMass(mat);
  double feed_uranium_fraction =
      cyclus::toolkit::UraniumQty(feed) / feed->quantity();
  Assays assays(feed_assay, product_assay, tails_assay);
  double swu_req = SwuRequired(qty, assays);
  NatUConverter feed_converter(feed_assay, tails_assay, feed_uranium_fraction);
  double feed_req = feed_converter.RequiredFeed(qty, product_assay);

  // pop amount from inventory and blob it into one material
  Material::Ptr r;
  try {
    // required so popping doesn't take out too much
    if (cyclus::AlmostEq(feed_req, inventory.quantity())) {
      r = cyclus::toolkit::Squash(inventory.PopN(inventory.count()));
    } else {
      r = inventory.Pop(feed_req, cyclus::eps_rsrc());
    }
  } catch (cyclus::Error& e) {
    std::stringstream ss;
    ss << " tried to remove " << feed_req << " from its inventory of size "
       << inventory.quantity();
    throw cyclus::ValueError(Agent::InformErrorMsg(ss.str()));
  }

  // "enrich" it, but pull out the composition and quantity we require from the
  // blob
  cyclus::Composition::Ptr comp = mat->comp();
  Material::Ptr response = r->ExtractComp(qty, comp);
  // Allocate the full cost of the feed and SWU to the product bid.
  r->unit_value(0.0);
  tails.Push(r);

  current_swu_capacity -= swu_req;

  intra_timestep_swu_ += swu_req;
  intra_timestep_feed_ += feed_req;
  RecordEnrichment_(feed_req, swu_req);

  LOG(cyclus::LEV_INFO5, "EnrFac") << prototype()
                                   << " has performed an enrichment: ";
  LOG(cyclus::LEV_INFO5, "EnrFac") << "   * Feed Qty: " << feed_req;
  LOG(cyclus::LEV_INFO5, "EnrFac") << "   * Feed Assay: "
                                   << assays.Feed() * 100;
  LOG(cyclus::LEV_INFO5, "EnrFac") << "   * Product Qty: " << qty;
  LOG(cyclus::LEV_INFO5, "EnrFac") << "   * Product Assay: "
                                   << assays.Product() * 100;
  LOG(cyclus::LEV_INFO5, "EnrFac") << "   * Tails Qty: "
                                   << TailsQty(qty, assays);
  LOG(cyclus::LEV_INFO5, "EnrFac") << "   * Tails Assay: "
                                   << assays.Tails() * 100;
  LOG(cyclus::LEV_INFO5, "EnrFac") << "   * SWU: " << swu_req;
  LOG(cyclus::LEV_INFO5, "EnrFac") << "   * Current SWU capacity: "
                                   << current_swu_capacity;

  return response;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Enrichment::RecordEnrichment_(double natural_u, double swu) {
  using cyclus::Context;
  using cyclus::Agent;

  LOG(cyclus::LEV_DEBUG1, "EnrFac") << prototype()
                                    << " has enriched a material:";
  LOG(cyclus::LEV_DEBUG1, "EnrFac") << "  * Amount: " << natural_u;
  LOG(cyclus::LEV_DEBUG1, "EnrFac") << "  *    SWU: " << swu;

  Context* ctx = Agent::context();
  ctx->NewDatum("Enrichments")
      ->AddVal("AgentId", id())
      ->AddVal("Time", ctx->time())
      ->AddVal("Natural_Uranium", natural_u)
      ->AddVal("SWU", swu)
      ->Record();
}
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
extern "C" cyclus::Agent* ConstructEnrichment(cyclus::Context* ctx) {
  return new Enrichment(ctx);
}

}  // namespace cycamore
