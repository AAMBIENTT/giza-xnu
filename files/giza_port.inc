
/* giza: let only n messages wait on a port, so a slow program always gets the newest refresh signal instead of a backlog */
extern void giza_port_limit(ipc_port_t port, unsigned int n);
void
giza_port_limit(ipc_port_t port, unsigned int n)
{
	if (IP_VALID(port)) { ipc_mqueue_set_qlimit(&port->ip_messages, n); }
}
