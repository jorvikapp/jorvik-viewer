// An object with a URL of its own, asking a web service too.
key    gRequest;
string gUrl;

default
{
    state_entry()
    {
        llRequestURL();
        gRequest = llHTTPRequest("https://example.com/api?q=" + llEscapeURL("a b"), [HTTP_METHOD, "GET", HTTP_MIMETYPE, "text/plain"], "");
    }

    http_request(key id, string method, string body)
    {
        if (method == URL_REQUEST_GRANTED)
            gUrl = body;
        else if (method == "GET")
            llHTTPResponse(id, 200, "Hello from " + llGetObjectName());
        else
            llHTTPResponse(id, 405, "");
    }

    http_response(key id, integer status, list metadata, string body)
    {
        if (id == gRequest)
            llOwnerSay((string)status + ": " + llGetSubString(body, 0, 99));
    }

    changed(integer change)
    {
        if (change & (CHANGED_REGION | CHANGED_REGION_START | CHANGED_OWNER))
            llResetScript();
    }
}
