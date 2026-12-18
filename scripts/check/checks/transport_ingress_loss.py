"""Regression guard for SILENT UDP LOSS in the experimental network transport (2026-11-11).

The owner (build fabdd0df3b): on login, pieces of the house and its lights never appeared until a teleport away and
back. The transport's receive pump read each datagram off the socket first and only then tried to publish it to
main's ingress queue; when main had fallen behind (the first-frame hitch, the login object burst) the publish failed
and the datagram was discarded, uncounted. An unreliable ObjectUpdate lost there is an object that never loads.

Two compiled fixtures of the real code:
  INGRESS  (scripts/check/transport_ingress_loss_fixture.cpp.in) LLTransportReceivePump's pollOne, room predicates,
           overflow drain, dropFull and the publish routing at the end of processParsed (lltransportreceivepump.h),
           over a fake socket, queues and arenas: with main full the owner keeps reading into its overflow; with the
           overflow full (or not allocatable) nothing is read (Backlogged, the datagram stays in the kernel buffer);
           the overflow drains to main in order; a refused publish after a read is counted by reliability and
           message; a 200-datagram burst against a slow main arrives complete, in order, with no drop.
  OUTBOUND (scripts/check/transport_deferred_send_fixture.cpp.in) the deferral tail of
           LLMessageSystem::sendTransportTemplateOnMain and pumpTransportDeferredSendsOnMain (message.cpp): a send
           the owner has no credit for waits (in order) and leaves when credits return; only a full deferral queue
           or a closed circuit drops it, counted.
One source scan stays (a negative guard): every bare DataFull in processParsed is a resent duplicate's re-ACK
marked "not a drop"; any other capacity refusal of a consumed datagram must go through dropFull().
"""
import re
from pathlib import Path

from checks._admission_fixture import body, execute

NAME = "transport-ingress-loss"
STAGE = "source"
DESCRIPTION = ("the network transport never discards a datagram silently: the real pump keeps or backlogs every "
               "datagram, counts any capacity drop, and outbound sends without credit wait")
GUARDS = ("Objects missing after login until a re-teleport: the transport's receive pump discarded UDP datagrams it "
          "had read when main's ingress queue was full, with no counter or log; outbound sends refused for owner "
          "credit vanished.")

PUMP = "indra/llmessage/lltransportreceivepump.h"
INGRESS = "indra/llmessage/lltransportingress.h"
MSG = "indra/llmessage/message.cpp"
MSG_H = "indra/llmessage/message.h"


def _ingress_unit(root):
    pump = (root / PUMP).read_text()
    ingress = (root / INGRESS).read_text()
    slots = re.search(r"static constexpr std::size_t kIngressDropSlots = \d+;", pump)
    if not slots:
        raise ValueError("kIngressDropSlots not found in " + PUMP)
    parsed = body(pump, "LLTransportRxStatus processParsed(")
    route = parsed[parsed.index("        const bool via_overflow"):parsed.rindex("}")]
    values = {
        "SCHEMA_ENTRY": body(pump, "struct LLTransportSchemaEntry"),
        "RX_STATUS": body(pump, "enum class LLTransportRxStatus"),
        "PUBLISH_STATUS": body(ingress, "enum class LLTransportPublishStatus"),
        "DROP_SLOTS": "    " + slots.group(0),
        "POLL": body(pump, "LLTransportRxStatus pollOne("),
        "INGRESS_ROOM": body(pump, "bool ingressHasRoomOnOwner()"),
        "DRAIN": body(pump, "bool drainOverflowOnOwner("),
        "ROUTE": route,
        "INCREMENT": body(pump, "static void incrementSaturating("),
        "MAIN_ROOM": body(pump, "bool mainHasRoomOnOwner()"),
        "OVERFLOW_EMPTY": body(pump, "bool overflowEmptyOnOwner()"),
        "OVERFLOW_ROOM": body(pump, "bool overflowHasRoomOnOwner()"),
        "NOTE_FULL": body(pump, "void noteMainFullForTest()"),
        "DROP_FULL": body(pump, "LLTransportRxStatus dropFull("),
        "FIND_SCHEMA": body(pump, "const LLTransportSchemaEntry* findSchema("),
    }
    unit = (root / "scripts/check/transport_ingress_loss_fixture.cpp.in").read_text()
    for token, value in values.items():
        unit = unit.replace("@" + token + "@", value)
    return unit, parsed


def _outbound_unit(root):
    msg = (root / MSG).read_text()
    hdr = (root / MSG_H).read_text()
    send = body(msg, "S32 LLMessageSystem::sendTransportTemplateOnMain(")
    tail = send[send.index("    pumpTransportDeferredSendsOnMain(UINT32_MAX);"):send.rindex("}")]
    limits = re.findall(r"    static constexpr size_t kTransportDeferredMax(?:Sends|Bytes) = [^;]+;", hdr)
    if len(limits) != 2:
        raise ValueError("kTransportDeferredMaxSends / kTransportDeferredMaxBytes not found in " + MSG_H)
    unit = (root / "scripts/check/transport_deferred_send_fixture.cpp.in").read_text()
    for token, value in (("TAIL", tail), ("SEND_STRUCT", body(hdr, "struct TransportDeferredSend")),
                         ("LIMITS", "\n".join(limits)),
                         ("PUMP", body(msg, "uint32_t LLMessageSystem::pumpTransportDeferredSendsOnMain(")),
                         ("CANCEL", body(msg, "void LLMessageSystem::cancelTransportDeferredSendsOnMain()"))):
        unit = unit.replace("@" + token + "@", value)
    return unit


def run(ctx, result):
    root = Path(ctx.root)
    try:
        ingress, parsed = _ingress_unit(root)
        outbound = _outbound_unit(root)
    except (OSError, ValueError) as error:
        result.fail("cannot cut the transport code out (renamed?): %s" % error)
        return
    execute(ctx, result, ingress, "transport-ingress")
    execute(ctx, result, outbound, "transport-outbound")

    # Negative guard: no capacity refusal of a consumed datagram bypasses dropFull().
    for m in re.finditer(r"LLTransportRxStatus::DataFull", parsed):
        line_start = parsed.rfind("\n", 0, m.start()) + 1
        if "not a drop" not in parsed[max(0, line_start - 300):m.end()]:
            result.fail(PUMP + " processParsed: a bare `LLTransportRxStatus::DataFull` that is not a resent "
                        "duplicate's re-ACK -- a consumed datagram refused without dropFull() is a SILENT drop: "
                        + parsed[line_start:m.end()].strip())
    if result.passed:
        result.summary = ("real pump: read only what can be kept (overflow, else Backlogged), in-order drain, counted "
                          "drops, lossless burst; outbound sends without credit deferred in order")
