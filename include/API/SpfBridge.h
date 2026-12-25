#pragma once

// The Elerium windows for The Elder Python Scrolls (SPF): its scripts ask what is open, read the
// lists and use / take / store / buy / sell what is in them, through commands with JSON in and out
// (docs/SPF_BRIDGE.md). Nothing here runs when SPF is not installed.

namespace Elerium::API::SpfBridge
{
	// kDataLoaded: ask for SPF's interface. Its answer comes back through OnMessage.
	void Request();
	// A message from another plugin; true when it was SPF's answer.
	bool OnMessage(const SKSE::MessagingInterface::Message& a_msg);
}
