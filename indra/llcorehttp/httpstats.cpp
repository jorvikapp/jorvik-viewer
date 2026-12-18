/**
 * @file llviewerstats.cpp
 * @brief LLViewerStats class implementation
 *
 * $LicenseInfo:firstyear=2002&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#include "httpstats.h"
#include "llerror.h"
#include "llnetworkmetrics.h"
#include "httpassettrial.h"
#include "httprequest.h"
#include "slenv.h"
#include <algorithm>

namespace LLCore
{
HTTPStats::HTTPStats()
{
    resetStats();
}


HTTPStats::~HTTPStats()
{
}

void HTTPStats::resetStats()
{
    mResutCodes.clear();
    mDataDown.reset();
    mDataUp.reset();
    mRequests = 0;
}


void HTTPStats::recordResultCode(S32 code)
{
    std::map<S32, S32>::iterator it;

    it = mResutCodes.find(code);

    if (it == mResutCodes.end())
        mResutCodes[code] = 1;
    else
        (*it).second = (*it).second + 1;

}

namespace
{
    std::string byte_count_converter(F32 bytes)
    {
        static const char unit_suffix[] = { 'B', 'K', 'M', 'G' };

        F32 value = bytes;
        int suffix = 0;

        while ((value > 1024.0) && (suffix < 3))
        {
            value /= 1024.0;
            ++suffix;
        }

        std::stringstream out;

        out << std::setprecision(4) << value << unit_suffix[suffix];

        return out.str();
    }
}

void HTTPStats::dumpStats()
{
    std::stringstream out;

    out << "HTTP DATA SUMMARY" << std::endl;
    out << "HTTP Transfer counts:" << std::endl;
    out << "Data Sent: " << byte_count_converter(mDataUp.getSum()) << "   (" << mDataUp.getSum() << ")" << std::endl;
    out << "Data Recv: " << byte_count_converter(mDataDown.getSum()) << "   (" << mDataDown.getSum() << ")" << std::endl;
    out << "Total requests: " << mRequests << "(request objects created)" << std::endl;
    out << std::endl;
    out << "Result Codes:" << std::endl << "--- -----" << std::endl;

    for (std::map<S32, S32>::iterator it = mResutCodes.begin(); it != mResutCodes.end(); ++it)
    {
        out << (*it).first << " " << (*it).second << std::endl;
    }

    LL_WARNS("HTTPCore") << out.str() << LL_ENDL;
}


}

// Numeric identifiers only: never pass URLs, hosts, headers or exception messages here.
// Minute boundaries are approximate for concurrent producers: bucket counters and
// maximum are sampled independently. Maximum is an exact observed value, but may
// straddle the count window. HTTP policy recording and this summary share a worker.
void LLCore::HTTPStats::dumpNetworkMetrics(uint64_t elapsedUsec) noexcept
{
    using namespace LLNetworkMetrics;
    if (!elapsedUsec) return;
    try
    {
        auto& data = registry();
        const double seconds = double(elapsedUsec) / 1000000.0;
        // (#1793) One summary line per minute. The per-class, per-method, poll and per-circuit
        // lines are developer detail (SL_DEV_BUILD + SLIPSTREAM_NET_METRICS_DETAIL=1); the counters are
        // taken either way so the window resets identically.
        const char* detailEnv = SL_DEV_GETENV("NET_METRICS_DETAIL");
        const bool detail = detailEnv && *detailEnv && *detailEnv != '0';
        const auto serviceTurns = data.serviceWakes.exchange(0, Relaxed);
        const auto pollCalls = data.servicePollCalls.exchange(0, Relaxed);
        const auto pollReturns = data.servicePollReturns.exchange(0, Relaxed);
        const auto pollErrors = data.servicePollErrors.exchange(0, Relaxed);
        const auto pollNoDesc = data.servicePollNoDescriptors.exchange(0, Relaxed);
        const auto wakeErrors = data.serviceNativeWakeErrors.exchange(0, Relaxed);
        const auto invalidInputs = data.invalidInputs.exchange(0, Relaxed);
        const auto summaryFailures = data.summaryAllocationFailures.exchange(0, Relaxed);
        const auto udpResends = data.udpResends.exchange(0, Relaxed);
        const auto udpSpurious = data.udpSpuriousHeuristic.exchange(0, Relaxed);
        if (detail)
        {
            LL_INFOS("NetworkMetrics") << "minute elapsed_s=" << seconds
                << " http_trial=" << AssetTrial::label() << " asset_h2_enabled=" << AssetTrial::enabled()
                << " physical_asset_connection_cap=none native_counts=cumulative"
                << " sampled_last_conn_ids=" << data.sampledLastConnectionIds.load(Relaxed)
                << " sampled_conn_id_capacity_unknown_total=" << data.sampleConnectionCapacityUnknown.load(Relaxed)
                << " http_service_turns_per_s=" << double(serviceTurns) / seconds
                << " http_poll_calls=" << pollCalls << " http_poll_returns=" << pollReturns
                << " http_poll_errors=" << pollErrors << " http_poll_no_descriptors=" << pollNoDesc
                << " http_native_wake_errors=" << wakeErrors << " invalid_inputs=" << invalidInputs
                << " summary_failures=" << summaryFailures << " udp_successful_resends=" << udpResends
                << " udp_spurious_heuristic=" << udpSpurious
                << " quantiles=bucket_upper_us interval_cut=approximate" << LL_ENDL;
        }
        std::size_t classesSeen = 0;
        uint64_t queueN = 0, queueP95Worst = 0, queueMax = 0, queueOver200 = 0, inFlightSum = 0;
        uint64_t refusedSum = 0, connectionsSum = 0, transferErrors = 0, retryEntriesSum = 0, retryWaitN = 0;
        for (std::size_t classId = 0; classId < ClassLimit; ++classId)
        {
            auto& value = data.classes[classId];
            if (!value.seen.load(Relaxed)) continue;
            const auto queue = value.queueWait.take();
            const auto retryWait = value.retryWait.take();
            U64 requests = 0, connections = 0;
            HttpRequest::getConnectionStats(static_cast<HttpRequest::policy_t>(classId), requests, connections);
            const auto within200 = value.queueWithin200ms.exchange(0, Relaxed);
            const auto over200 = value.queueOver200ms.exchange(0, Relaxed);
            const auto refused = value.admissionRefused.exchange(0, Relaxed);
            const auto retryEntries = value.retryEntries.exchange(0, Relaxed);
            ++classesSeen;
            queueN += queue.count;
            queueP95Worst = std::max<uint64_t>(queueP95Worst, queue.p95);
            queueMax = std::max<uint64_t>(queueMax, queue.maximum);
            queueOver200 += over200;
            inFlightSum += value.inFlight.load(Relaxed);
            refusedSum += refused;
            connectionsSum += connections;
            transferErrors += value.nativeTransferErrors.load(Relaxed);
            retryEntriesSum += retryEntries;
            retryWaitN += retryWait.count;
            if (!detail) continue;
            LL_INFOS("NetworkMetrics") << "class=" << classId
                << " policy_queue_n=" << queue.count << " p50_us=" << queue.p50
                << " p95_us=" << queue.p95 << " max_observed_us=" << queue.maximum
                << " retry_wait_n=" << retryWait.count << " p50_us=" << retryWait.p50
                << " p95_us=" << retryWait.p95 << " max_observed_us=" << retryWait.maximum
                << " queue_le_200ms=" << within200
                << " queue_gt_200ms=" << over200
                << " in_flight=" << value.inFlight.load(Relaxed)
                << " admission_refused_queue_full=" << refused
                << " policy_in_flight_limit=" << value.policyInFlightLimit.load(Relaxed)
                << " native_connections_created_total=" << connections
                << " native_connect_info_unknown_total=" << value.nativeConnectInfoUnknown.load(Relaxed)
                << " native_h2_version_finalizations_total=" << value.nativeH2VersionFinals.load(Relaxed)
                << " h2_successful_final_hop_streams_total=" << value.nativeH2SuccessfulFinalHops.load(Relaxed)
                << " h1_successful_final_hops_total=" << value.nativeH1SuccessfulFinalHops.load(Relaxed)
                << " native_protocol_unknown_total=" << value.nativeProtocolUnknown.load(Relaxed)
                << " native_transfer_errors_total=" << value.nativeTransferErrors.load(Relaxed)
                << " sample_scope=active_handles_last_native_info_not_wire_streams"
                << " sampled_h2_version_handles=" << value.sampledH2VersionHandles.load(Relaxed)
                << " sampled_h2_version_peak_lifetime=" << value.sampledH2VersionPeakLifetime.load(Relaxed)
                << " sample_protocol_unknown_total=" << value.sampleProtocolUnknown.load(Relaxed)
                << " sample_conn_id_unknown_total=" << value.sampleConnectionIdUnknown.load(Relaxed)
                << " texture_option_alloc_retries=" << value.textureOptionAllocRetries.load(Relaxed)
                << " texture_option_alloc_drops_rederivable=" << value.textureOptionAllocDrops.load(Relaxed)
                << " retry_entries=" << retryEntries << LL_ENDL;
        }
        static const char* const methods[] = {"GET", "POST", "PUT", "DELETE", "PATCH", "COPY", "MOVE", "UNKNOWN"};
        uint64_t retriedFinalRequests = 0, retriesByFinalStatus = 0;
        for (std::size_t method = 0; method < MethodLimit; ++method)
        {
            for (std::size_t status = 0; status < StatusLimit; ++status)
            {
                auto& value = data.methods[method][status];
                const auto entries = value.entries.exchange(0, Relaxed);
                const auto requests = value.finalRequests.exchange(0, Relaxed);
                const auto retries = value.finalRetries.exchange(0, Relaxed);
                if (!entries && !requests && !retries) continue;
                retriedFinalRequests += requests;
                retriesByFinalStatus += retries;
                if (!detail) continue;
                int type = 0, code = 0;
                statusPair(status, type, code);
                LL_INFOS("NetworkMetrics") << "method=" << methods[method]
                    << " status_type=" << type << " status_code=" << code
                    << " retry_entries=" << entries << " retried_final_requests=" << requests
                    << " retries_by_final_status=" << retries << LL_ENDL;
            }
        }
        const auto gap = data.pollGap.take();
        uint64_t pollEndTotal = 0, pollCancelTotal = 0;
        uint64_t pollEnds[6], pollCancels[5];
        for (int i = 0; i < 6; ++i) { pollEnds[i] = data.pollEnds[i].exchange(0, Relaxed); pollEndTotal += pollEnds[i]; }
        for (int i = 0; i < 5; ++i) { pollCancels[i] = data.pollCancels[i].exchange(0, Relaxed); pollCancelTotal += pollCancels[i]; }
        if (detail)
        {
            LL_INFOS("NetworkMetrics") << "poll_gap_n=" << gap.count << " p50_us=" << gap.p50
                << " p95_us=" << gap.p95 << " max_observed_us=" << gap.maximum
                << " end_timeout=" << pollEnds[0] << " end_502=" << pollEnds[1] << " end_504=" << pollEnds[2]
                << " end_200_empty=" << pollEnds[3] << " end_200_events=" << pollEnds[4] << " end_other=" << pollEnds[5]
                << " cancel_explicit=" << pollCancels[0] << " cancel_404=" << pollCancels[1]
                << " cancel_library=" << pollCancels[2] << " cancel_exhausted=" << pollCancels[3]
                << " cancel_shutdown=" << pollCancels[4] << LL_ENDL;
        }
        // Fixed latest-per-slot values, lifetime counters for that incarnation.
        // A slot can be replaced after close; global minute totals retain all resends.
        std::size_t udpSlots = 0;
        for (std::size_t slot = 0; slot < CircuitLimit; ++slot)
        {
            UdpSample value;
            if (!udpRead(slot, value)) continue;
            ++udpSlots;
            if (!detail) continue;
            LL_INFOS("NetworkMetrics") << "udp_slot=" << slot << " incarnation=" << value.incarnation
                << " lifetime_resends=" << value.resends << " lifetime_spurious_heuristic=" << value.spuriousHeuristic
                << " shadow_ack_samples=" << value.samples << " shadow_srtt_us=" << value.srttUsec
                << " shadow_rttvar_us=" << value.rttvarUsec << " last_resend_rto_us=" << value.rtoUsec << LL_ENDL;
        }
        LL_INFOS("NetworkMetrics") << "summary elapsed_s=" << seconds
            << " http_trial=" << AssetTrial::label() << " classes=" << classesSeen
            << " service_turns_per_s=" << double(serviceTurns) / seconds
            << " poll_calls=" << pollCalls << " poll_errors=" << pollErrors
            << " queue_n=" << queueN << " queue_p95_worst_us=" << queueP95Worst << " queue_max_us=" << queueMax
            << " queue_gt_200ms=" << queueOver200 << " in_flight=" << inFlightSum
            << " admission_refused=" << refusedSum << " connections_total=" << connectionsSum
            << " transfer_errors_total=" << transferErrors
            << " retry_entries=" << retryEntriesSum << " retry_wait_n=" << retryWaitN
            << " retried_final=" << retriedFinalRequests << " retries_by_final=" << retriesByFinalStatus
            << " eq_poll_n=" << gap.count << " eq_gap_p95_us=" << gap.p95 << " eq_gap_max_us=" << gap.maximum
            << " eq_ends=" << pollEndTotal << " eq_cancels=" << pollCancelTotal
            << " udp_circuits=" << udpSlots << " udp_resends=" << udpResends << " udp_spurious=" << udpSpurious
            << " wake_errors=" << wakeErrors << " invalid_inputs=" << invalidInputs
            << " summary_failures=" << summaryFailures << LL_ENDL;
    }
    catch (...)
    {
        // Telemetry alone is re-derivable. Retry at the next minute; never change
        // an operation's status, replay a write, or enter the worker's fatal OOM path.
        registry().summaryAllocationFailures.fetch_add(1, Relaxed);
    }
}
