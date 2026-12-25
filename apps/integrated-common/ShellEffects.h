#pragma once

#include <span>

#include "FeatureLink.h"
#include "iv/integrated/app/IntegratedCmd.h"
#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/EffectRunner.h"

namespace iv::apps {

// Carries out the commands of the shell: stopping widgets goes to their links,
// and the layout and the alignments to the settings.
class ShellEffects final : public mvu::EffectRunner<integrated::IntegratedCmd,
                                                    integrated::IntegratedMsg> {
 public:
  // The links, in the order of integrated::Widget, and the settings must
  // outlive this object. Without settings, a layout or an alignment is not
  // kept.
  ShellEffects(std::span<FeatureLink* const> i_links,
               kvstorage::Store* o_settings);

  void run(const integrated::IntegratedCmd& i_cmd,
           const mvu::Dispatch<integrated::IntegratedMsg>& i_dispatch) override;

 private:
  std::span<FeatureLink* const> m_links;
  kvstorage::Store* m_settings;
};

}  // namespace iv::apps
