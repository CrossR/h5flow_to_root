#include <algorithm>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

#include "hep_evd.h"

#include "ndlar_io/common.hpp"
#include "ndlar_io/geometry.hpp"
#include "ndlar_io/interface.hpp"
#include "ndlar_io/reader_app.hpp"

#if defined(ROOT_FOUND)
#include "ndlar_io/to_root.hpp"
#endif

namespace
{

struct CLIArgs
{
    std::string h5flow_file = "";
    ndlar_io::paths::HitType hit_type = ndlar_io::paths::HitType::Prompt;
    bool has_mc = true;
    bool display = false;
    std::string output_path = "event_products.root";
};

void print_usage(const char *prog_name)
{
    std::cerr << "Usage: " << prog_name << " <h5flow_file.hdf5> [options]" << std::endl;
    std::cerr << "Converts an h5flow file to a ROOT file." << std::endl;
    std::cerr << "Options:" << std::endl;
    std::cerr << "  --output <path>    : Output ROOT file. Default is 'event_products.root'." << std::endl;
    std::cerr << "  --hit-type <type>  : Which hits to read: prompt (default), merged or final." << std::endl;
    std::cerr << "  --data             : The input is real data, so has no MC truth." << std::endl;
    std::cerr << "  --display          : Also show each event in the HepEVD event display." << std::endl;
    std::cerr << "  -h, --help         : Show this message." << std::endl;
}

// Returns nothing if the help message was asked for.
std::optional<CLIArgs> parse_cli_args(int argc, char **argv)
{
    CLIArgs args;

    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];

        // The value following an option, such as the path after --output.
        const auto value = [&]() -> std::string
        {
            if (i + 1 >= argc)
                throw std::invalid_argument(arg + " needs a value");
            return argv[++i];
        };

        if (arg == "-h" || arg == "--help")
        {
            return std::nullopt;
        }
        else if (arg == "--hit-type")
        {
            const std::string hit_type = value();

            if (hit_type == "prompt")
                args.hit_type = ndlar_io::paths::HitType::Prompt;
            else if (hit_type == "merged")
                args.hit_type = ndlar_io::paths::HitType::Merged;
            else if (hit_type == "final")
                args.hit_type = ndlar_io::paths::HitType::Final;
            else
                throw std::invalid_argument("Invalid hit type: " + hit_type);
        }
        else if (arg == "--data")
        {
            args.has_mc = false;
        }
        else if (arg == "--display")
        {
            args.display = true;
        }
        else if (arg == "--output")
        {
            args.output_path = value();
        }
        else if (!arg.empty() && arg[0] != '-' && args.h5flow_file.empty())
        {
            args.h5flow_file = arg;
        }
        else
        {
            throw std::invalid_argument("Unexpected argument: " + arg);
        }
    }

    if (args.h5flow_file.empty())
        throw std::invalid_argument("Missing required argument: <h5flow_file.hdf5>");

    return args;
}

// Print the truth for the first few hits that have any.
void print_debug_matches(const ndlar_io::EventProducts &ev)
{
    int printed = 0;
    for (size_t i = 0; i < ev.hit_truth.pdg.size() && printed < ndlar_io::kDebugMatchPrintLimit; ++i)
    {
        // Skip hits with no matches or where the first match is segment 0
        if (ev.hit_truth.segmentID[i].empty() || ev.hit_truth.segmentID[i][0] == 0)
            continue;

        std::cout << "  Hit " << i << " -> PDG: " << ev.hit_truth.pdg[i][0] << ", frac: " << ev.hit_truth.packetFrac[i][0] << "\n";
        ++printed;
    }

    if (printed == 0)
        std::cout << "  No matches found for this event.\n";
}

// Show one event in HepEVD. Blocks until the user moves on from the browser.
void display_event(HepEVD::HepEVDServer &server, const ndlar_io::EventProducts &ev)
{
    HepEVD::Hits evd_hits;
    HepEVD::MCHits evd_mc_hits;

    for (size_t i = 0; i < ev.hits.size(); ++i)
    {
        const HepEVD::Position position({ev.hits.x[i], ev.hits.y[i], ev.hits.z[i]});
        evd_hits.emplace_back(HepEVD::Hit(position, ev.hits.E[i]));

        // Data has no truth, and some MC hits have no matches.
        if (i >= ev.hit_truth.packetFrac.size() || ev.hit_truth.packetFrac[i].empty())
            continue;

        // Colour the hit by whatever contributed the most to it.
        const auto &fractions = ev.hit_truth.packetFrac[i];
        const size_t best = std::max_element(fractions.begin(), fractions.end()) - fractions.begin();
        evd_mc_hits.push_back(HepEVD::MCHit(position, ev.hit_truth.pdg[i][best], ev.hits.E[i]));
    }

    server.addHits(evd_hits);
    server.addMCHits(evd_mc_hits);
    server.startServer();
    server.resetServer();
}

void run(const CLIArgs &args)
{
    // Opened first, so a bad input file fails before any output is touched.
    const ndlar_io::HDF5EventProvider provider(args.h5flow_file, args.hit_type, args.has_mc);

#if defined(ROOT_FOUND)
    ndlar_io::RootWriter root_writer(args.output_path, args.has_mc);
#else
    std::cerr << "Warning: built without ROOT, so no output file will be written." << std::endl;
#endif

    std::unique_ptr<HepEVD::HepEVDServer> server;
    if (args.display)
        server = std::make_unique<HepEVD::HepEVDServer>(ndlar_io::get_ndlar_geometry());

    const size_t num_events = provider.get_num_events();

    // Print progress every 1/10/100/1000 events, depending on the file size.
    size_t info_interval = 1;
    if (num_events > 10000)
        info_interval = 1000;
    else if (num_events > 1000)
        info_interval = 100;
    else if (num_events > 100)
        info_interval = 10;

    for (size_t i = 0; i < num_events; ++i)
    {
        auto ev = provider.get_event(i);

        if (i % info_interval == 0)
        {
            if (args.has_mc)
                print_debug_matches(ev);

            std::cout << "Event " << i << ": trigger=" << ev.info.trigger_id << ", hits=" << ev.hits.size() << ", spill=" << ev.info.spill_id
                      << ", traj=" << ev.particles.id.size() << ", nu_vtx=" << ev.interactions.id.size() << std::endl;
        }

        if (server)
            display_event(*server, ev);

#if defined(ROOT_FOUND)
        // The input files don't have run or subrun numbers. The event is moved
        // into the writer, so this has to be the last use of it.
        root_writer.Fill(std::move(ev), 0, 0);
#endif
    }

#if defined(ROOT_FOUND)
    root_writer.Write();
    std::cout << "Wrote " << num_events << " events to '" << args.output_path << "'." << std::endl;
#endif
}

} // namespace

int ndlar_io::run_reader_app(int argc, char **argv)
{
    std::optional<CLIArgs> args;
    try
    {
        args = parse_cli_args(argc, argv);
    }
    catch (const std::invalid_argument &err)
    {
        std::cerr << "Error: " << err.what() << std::endl;
        print_usage(argv[0]);
        return 1;
    }

    if (!args)
    {
        print_usage(argv[0]);
        return 0;
    }

    try
    {
        run(*args);
    }
    catch (const std::exception &err)
    {
        std::cerr << "Error: " << err.what() << std::endl;
        return 1;
    }

    return 0;
}
